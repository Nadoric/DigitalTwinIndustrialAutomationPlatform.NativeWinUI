#include "Core.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>

namespace DigitalTwin
{
    void ValidateRecognitionProducts(const std::vector<Product>& products)
    {
        for (const auto& product : products)
        {
            product.Validate();
            if (product.schemaVersion != 2)
            {
                throw std::invalid_argument(
                    "Legacy products require reenrollment using grayscale-before-filter"
                );
            }
        }
    }

    Decision Recognize(
        const cv::Mat& source,
        const std::vector<Product>& products,
        double areaTolerance,
        double perimeterTolerance,
        std::stop_token stop
    )
    {
        if (source.empty() || !std::isfinite(areaTolerance) || areaTolerance < 0
            || areaTolerance > 100 || !std::isfinite(perimeterTolerance) || perimeterTolerance < 0
            || perimeterTolerance > 100)
        {
            throw std::invalid_argument("Invalid recognition input or tolerances");
        }
        ValidateRecognitionProducts(products);
        Decision result;
        bool sameResolution = false;
        bool validTarget = false;
        int matches = 0;
        bool empty = true;
        std::map<std::string, Measurement> measurements;
        for (const auto& product : products)
        {
            if (stop.stop_requested())
            {
                throw std::runtime_error("Recognition cancelled");
            }
            if (product.width != source.cols || product.height != source.rows)
            {
                continue;
            }
            sameResolution = true;
            const auto key = RecipeJson(product.recipe).dump();
            auto found = measurements.find(key);
            if (found == measurements.end())
            {
                found = measurements.emplace(key, Measure(source, product.recipe)).first;
            }
            const auto& measurement = found->second;
            empty = empty && measurement.stats.count == 0;
            if (result.display.empty())
            {
                result.display = measurement.annotated;
            }
            if (!measurement.IsSingleTarget())
            {
                continue;
            }
            validTarget = true;
            const auto areaError = RelativeError(measurement.stats.area, product.area);
            const auto perimeterError =
                RelativeError(measurement.stats.perimeter, product.perimeter);
            if (!result.product)
            {
                result.area = measurement.stats.area;
                result.perimeter = measurement.stats.perimeter;
            }
            if (areaError <= areaTolerance && perimeterError <= perimeterTolerance)
            {
                ++matches;
                result.product = product;
                result.area = measurement.stats.area;
                result.perimeter = measurement.stats.perimeter;
                result.areaError = areaError;
                result.perimeterError = perimeterError;
                result.display = measurement.annotated;
            }
        }
        if (!sameResolution)
        {
            result.status = RecognitionStatus::ResolutionMismatch;
            result.description = "采样分辨率与产品类不一致，未发送";
        }
        else if (!validTarget)
        {
            result.status = RecognitionStatus::InvalidTarget;
            result.description = "无有效单目标或存在多个目标，未发送";
        }
        else if (matches == 0)
        {
            result.status = RecognitionStatus::NoMatch;
            result.description = "未匹配到产品类，未发送";
        }
        else if (matches > 1)
        {
            result.status = RecognitionStatus::Ambiguous;
            result.description = "多个产品类同时符合误差，未发送";
        }
        else
        {
            result.status = RecognitionStatus::Recognized;
            result.description = "识别成功：" + result.product->name;
        }
        if (result.status != RecognitionStatus::Recognized)
        {
            result.product.reset();
        }
        if (result.display.empty())
        {
            result.display = source.clone();
        }
        result.isEmpty = sameResolution && empty;
        result.hasGeometry = validTarget;
        return result;
    }

    std::string RobotMessage(
        const std::string& runId,
        std::int64_t sequence,
        const Decision& decision,
        const std::string& itemId,
        const std::string& domain,
        const std::string& preview
    )
    {
        if (decision.status != RecognitionStatus::Recognized || !decision.product)
        {
            throw std::invalid_argument("Only uniquely recognized products may be sent");
        }
        decision.product->Validate();
        if (runId.empty() || sequence < 1
            || (decision.hasGeometry
                && (!std::isfinite(decision.area) || decision.area <= 0
                    || !std::isfinite(decision.perimeter) || decision.perimeter <= 0
                    || !std::isfinite(decision.areaError) || decision.areaError < 0
                    || !std::isfinite(decision.perimeterError) || decision.perimeterError < 0)))
        {
            throw std::invalid_argument("Invalid robot message identity or feature values");
        }
        const Json message = {
            {"type", "product_recognized"},
            {"version", itemId.empty() ? 1 : 2},
            {"itemId", itemId.empty() ? Json(nullptr) : Json(itemId)},
            {"runId", runId},
            {"sequence", sequence},
            {"timestamp", Timestamp()},
            {"productId", decision.product->id},
            {"productType", decision.product->name},
            {"areaPx2", decision.hasGeometry ? Json(decision.area) : Json(nullptr)},
            {"perimeterPx", decision.hasGeometry ? Json(decision.perimeter) : Json(nullptr)},
            {"areaErrorPercent", decision.hasGeometry ? Json(decision.areaError) : Json(nullptr)},
            {"perimeterErrorPercent",
             decision.hasGeometry ? Json(decision.perimeterError) : Json(nullptr)},
            {"recognitionMethod", decision.method},
            {"yolo", decision.yoloEvidence},
            {"executionDomain", domain},
            {"imageJpeg", preview.empty() ? Json(nullptr) : Json(preview)}
        };
        return message.dump();
    }

    Json AutomaticSample::ToJson() const
    {
        const Json detail = {
            {"Status", static_cast<int>(decision.status)},
            {"Product", decision.product ? decision.product->ToJson() : Json(nullptr)},
            {"Area", decision.hasGeometry ? Json(decision.area) : Json(nullptr)},
            {"Perimeter", decision.hasGeometry ? Json(decision.perimeter) : Json(nullptr)},
            {"AreaErrorPercent", decision.areaError},
            {"PerimeterErrorPercent", decision.perimeterError},
            {"Description", decision.description},
            {"Method", decision.method},
            {"Yolo", decision.yoloEvidence}
        };
        return {
            {"RunId", runId},
            {"Sequence", sequence},
            {"Time", time},
            {"Decision", detail},
            {"Sent", sent},
            {"Message", message.empty() ? Json(nullptr) : Json(message)},
            {"ElapsedMs", elapsedMs},
            {"ItemId", itemId.empty() ? Json(nullptr) : Json(itemId)},
            {"WorkflowState", workflowState},
            {"ExecutionDomain", executionDomain}
        };
    }

    void RunAutomatic(
        FrameSource capture,
        const std::vector<Product>& products,
        const Preferences& settings,
        RobotClient& robot,
        const fs::path& logPath,
        SampleCallback report,
        std::stop_token stop
    )
    {
        settings.ValidateAutomation();
        ValidateRecognitionProducts(products);
        if (products.empty())
        {
            throw std::invalid_argument("Load at least one product before automatic recognition");
        }
        fs::create_directories(logPath.parent_path());
        std::ofstream log(logPath, std::ios::binary | std::ios::trunc);
        log.exceptions(std::ios::badbit | std::ios::failbit);
        const auto runId = NewId();
        const auto interval = std::chrono::duration<double>(1.0 / settings.samplingHz);
        auto nextDue = std::chrono::steady_clock::now();
        std::int64_t sequence = 0;
        while (!stop.stop_requested())
        {
            if (!robot.IsConnected())
            {
                throw std::runtime_error("Robot disconnected; automatic recognition stopped");
            }
            auto frame = capture();
            if (stop.stop_requested())
            {
                break;
            }
            if (frame.empty())
            {
                throw std::runtime_error("Camera returned an empty frame");
            }
            if (std::chrono::steady_clock::now() < nextDue)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            AutomaticSample sample;
            sample.runId = runId;
            sample.sequence = ++sequence;
            sample.time = Timestamp();
            const auto started = std::chrono::steady_clock::now();
            sample.decision = Recognize(
                frame, products, settings.areaTolerance, settings.perimeterTolerance, stop
            );
            if (stop.stop_requested())
            {
                break;
            }
            if (sample.decision.status == RecognitionStatus::Recognized)
            {
                sample.message =
                    robot.Send(runId, sequence, sample.decision, settings.sendTimeout, stop);
                sample.sent = true;
            }
            sample.elapsedMs = std::chrono::duration<double, std::milli>(
                                   std::chrono::steady_clock::now() - started
            )
                                   .count();
            log << sample.ToJson().dump() << '\n';
            log.flush();
            report(std::move(sample), std::move(frame));
            // 每次按本帧开始时间排下一周期，处理落后时跳过周期，不积压发送。
            nextDue = std::max(
                nextDue + std::chrono::duration_cast<std::chrono::steady_clock::duration>(interval),
                std::chrono::steady_clock::now()
            );
        }
    }
}
