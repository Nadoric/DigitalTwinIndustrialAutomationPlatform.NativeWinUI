#include "Core.h"

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <set>

namespace DigitalTwin
{
    ArrivalGate::ArrivalGate(int stableFrames) : stableFrames_(stableFrames)
    {
        if (stableFrames < 1 || stableFrames > 20)
        {
            throw std::invalid_argument("稳定采样数须为 1～20");
        }
    }

    bool ArrivalGate::Observe(bool empty, const std::string& productId, std::int64_t trackId)
    {
        if (empty)
        {
            present_ = 0;
            candidate_.clear();
            if (++empty_ >= stableFrames_)
            {
                armed_ = true;
                itemId_.clear();
            }
            return false;
        }
        empty_ = 0;
        if (!armed_)
        {
            return false;
        }
        if (itemId_.empty())
        {
            itemId_ = NewId();
        }
        if (candidate_ != productId || track_ != trackId)
        {
            candidate_ = productId;
            track_ = trackId;
            present_ = 0;
        }
        if (++present_ < stableFrames_)
        {
            return false;
        }
        armed_ = false;
        return true;
    }

    const std::string& ArrivalGate::ItemId() const
    {
        return itemId_;
    }

    bool ArrivalGate::IsArmed() const
    {
        return armed_;
    }

    FrameInput ProductSampleInput(const std::vector<Product>& products, int stableFrames)
    {
        if (products.empty() || stableFrames < 1 || stableFrames > 20)
        {
            throw std::invalid_argument("产品库样本仿真需要有效产品和稳定采样数");
        }

        struct State
        {
            std::vector<Product> products;
            int stable;
            std::uint64_t position = 0;
            bool empty = true;
            std::size_t loaded = static_cast<std::size_t>(-1);
            cv::Mat sample;
        };

        auto state = std::make_shared<State>();
        state->products = products;
        state->stable = stableFrames;
        for (const auto& product : products)
        {
            if (!fs::is_regular_file(product.directory / L"original.png"))
            {
                throw std::invalid_argument("产品库原图缺失，请重新加载产品档案");
            }
        }
        return {
            [state]
            {
                const int emptyFrames = state->stable + 1;
                const int cycle = emptyFrames + state->stable + 2;
                const auto index =
                    static_cast<std::size_t>((state->position / cycle) % state->products.size());
                state->empty = state->position++ % cycle < static_cast<unsigned int>(emptyFrames);
                if (state->empty)
                {
                    return cv::Mat(
                        state->products.front().height,
                        state->products.front().width,
                        CV_8UC3,
                        cv::Scalar::all(255)
                    );
                }
                if (state->loaded != index)
                {
                    state->sample = ReadImage(state->products[index].directory / L"original.png");
                    state->loaded = index;
                }
                return state->sample.clone();
            },
            true,
            [state]
            {
                return state->empty;
            }
        };
    }

    FrameInput ImageSequenceInput(const fs::path& directory)
    {
        auto files = std::make_shared<std::vector<fs::path>>();
        const std::set<std::wstring> extensions = {
            L".png", L".jpg", L".jpeg", L".bmp", L".tif", L".tiff"
        };
        for (const auto& entry : fs::directory_iterator(directory))
        {
            auto extension = entry.path().extension().wstring();
            std::transform(extension.begin(), extension.end(), extension.begin(), towlower);
            if (entry.is_regular_file() && extensions.contains(extension))
            {
                files->push_back(entry.path());
            }
        }
        std::sort(
            files->begin(),
            files->end(),
            [](const auto& a, const auto& b)
            {
                auto left = a.filename().wstring();
                auto right = b.filename().wstring();
                std::transform(left.begin(), left.end(), left.begin(), towlower);
                std::transform(right.begin(), right.end(), right.begin(), towlower);
                return left < right;
            }
        );
        if (files->empty())
        {
            throw std::invalid_argument("图片回放目录内没有支持的图片");
        }
        auto index = std::make_shared<std::size_t>(0);
        return {
            [files, index]
            {
                if (*index == files->size())
                {
                    throw FrameSequenceEnded();
                }
                return ReadImage(files->at((*index)++));
            },
            true,
            {}
        };
    }

    std::string EncodePreview(const cv::Mat& image)
    {
        if (image.empty())
        {
            return {};
        }
        cv::Mat resized;
        const double scale = std::min(1.0, 320.0 / std::max(image.cols, image.rows));
        cv::resize(image, resized, {}, scale, scale, cv::INTER_AREA);
        std::vector<unsigned char> bytes;
        cv::imencode(".jpg", resized, bytes, {cv::IMWRITE_JPEG_QUALITY, 72});
        if (bytes.size() > 36000)
        {
            return {};
        }
        constexpr const char* alphabet =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string encoded;
        for (std::size_t index = 0; index < bytes.size(); index += 3)
        {
            const auto remaining = bytes.size() - index;
            const unsigned int value =
                static_cast<unsigned int>(bytes[index]) << 16
                | (remaining > 1 ? static_cast<unsigned int>(bytes[index + 1]) << 8 : 0)
                | (remaining > 2 ? bytes[index + 2] : 0);
            encoded += alphabet[(value >> 18) & 63];
            encoded += alphabet[(value >> 12) & 63];
            encoded += remaining > 1 ? alphabet[(value >> 6) & 63] : '=';
            encoded += remaining > 2 ? alphabet[value & 63] : '=';
        }
        return encoded;
    }

    void RunSorting(
        FrameInput input,
        const std::vector<Product>& products,
        Preferences settings,
        RobotClient& robot,
        const fs::path& logPath,
        SampleCallback report,
        std::stop_token stop,
        std::function<void(std::string)> progress
    )
    {
        using Clock = std::chrono::steady_clock;
        if (stop.stop_requested())
        {
            throw std::runtime_error("自动运行已取消");
        }
        settings.useTwinSimulation = robot.ExecutionDomain() == "TwinSimulation";
        settings.requireRobotFeedback = settings.requireRobotFeedback || settings.useTwinSimulation;
        settings.ValidateAutomation();
        ValidateRecognitionProducts(products);
        if (products.empty()
            || std::any_of(
                products.begin(),
                products.end(),
                [&](const auto& product)
                {
                    return product.width != products.front().width
                           || product.height != products.front().height;
                }
            ))
        {
            throw std::invalid_argument("产品库不能为空，且所有参考产品必须使用相同分辨率");
        }
        std::unique_ptr<YoloSession> model;
        DetectionTracker tracker(
            settings.yolo.at("TrackIou").get<double>(), settings.yolo.at("MissingFrames").get<int>()
        );
        if (settings.engine != "Contour")
        {
            ValidateYoloAutomation(settings, products);
            model = std::make_unique<YoloSession>(settings.yolo.at("Model"));
            for (const auto& key :
                 {std::pair{"ExpectedModelSha256", "ModelSha256"},
                  std::pair{"ExpectedLabelsSha256", "LabelsSha256"}})
            {
                const auto expected = settings.yolo.value(key.first, std::string());
                if (!expected.empty()
                    && expected != model->Metadata().at(key.second).get<std::string>())
                {
                    throw std::runtime_error("模型或类别表内容已变更，请重新核对映射并应用配置");
                }
            }
        }
        const auto runId = NewId();
        fs::create_directories(logPath.parent_path());
        std::ofstream log(logPath, std::ios::binary | std::ios::trunc);
        log.exceptions(std::ios::badbit | std::ios::failbit);
        const auto write = [&](const Json& event)
        {
            log << event.dump() << '\n';
            log.flush();
        };
        RunTrace trace(
            logPath, runId, products, settings, model ? model->Metadata() : Json(nullptr)
        );
        ArrivalGate arrival(settings.stableFrames);
        const double hz =
            model ? settings.yolo.at("InferenceHz").get<double>() : settings.samplingHz;
        const auto interval = std::chrono::duration<double>(1.0 / hz);
        const double stableTimeout = std::max(
            10.0,
            (settings.stableFrames + (model ? settings.yolo.at("MissingFrames").get<int>() : 0) + 1)
                / hz * 2
        );
        auto next = Clock::now();
        std::optional<Clock::time_point> arrivalSince;
        std::int64_t sequence = 0;
        try
        {
            while (!stop.stop_requested())
            {
                if (!robot.IsConnected())
                {
                    throw std::runtime_error("执行端已断开，自动识别停止");
                }
                while (input.sequential && !stop.stop_requested() && Clock::now() < next)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                }
                if (stop.stop_requested())
                {
                    break;
                }
                auto frame = input.capture();
                if (frame.empty())
                {
                    throw std::runtime_error("采集图像为空");
                }
                if (input.sequential
                    && (frame.cols != products.front().width
                        || frame.rows != products.front().height))
                {
                    throw std::runtime_error("回放帧分辨率与产品档案不一致");
                }
                if (!input.sequential && Clock::now() < next)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    continue;
                }
                const auto started = Clock::now();
                AutomaticSample sample;
                sample.runId = runId;
                sample.sequence = ++sequence;
                sample.time = Timestamp();
                sample.executionDomain = robot.ExecutionDomain();
                if (input.simulationEmpty && input.simulationEmpty())
                {
                    sample.decision.isEmpty = true;
                    sample.decision.hasGeometry = false;
                    sample.decision.display = frame.clone();
                    sample.decision.method = settings.engine;
                    sample.decision.description = "沙盘仿真空场，等待下一件产品";
                    sample.decision.status = RecognitionStatus::InvalidTarget;
                }
                else
                {
                    sample.decision =
                        model ? EvaluateYolo(
                                    frame, model->Predict(frame), settings, products, tracker, stop
                                )
                              : Recognize(
                                    frame,
                                    products,
                                    settings.areaTolerance,
                                    settings.perimeterTolerance,
                                    stop
                                );
                }
                if (stop.stop_requested())
                {
                    break;
                }
                auto& decision = sample.decision;
                const auto track =
                    !decision.yoloEvidence.is_null()
                            && !decision.yoloEvidence.at("SelectedTrackId").is_null()
                        ? decision.yoloEvidence.at("SelectedTrackId").get<std::int64_t>()
                        : 0;
                const bool triggered = arrival.Observe(
                    decision.isEmpty, decision.product ? decision.product->id : "", track
                );
                sample.itemId = arrival.ItemId();
                sample.workflowState = sample.itemId.empty() ? "等待清空/到料" : "等待离场（去重）";
                if (!sample.itemId.empty())
                {
                    if (!arrivalSince)
                    {
                        arrivalSince = Clock::now();
                    }
                    trace.Observe(sample.itemId, sequence, frame, decision, triggered);
                }
                else
                {
                    arrivalSince.reset();
                }
                std::string fault;
                try
                {
                    if (!triggered && arrival.IsArmed() && arrivalSince
                        && std::chrono::duration<double>(Clock::now() - *arrivalSince).count()
                               > stableTimeout)
                    {
                        throw std::runtime_error("到料后长期无法稳定识别，请处理产品");
                    }
                    if (triggered)
                    {
                        if (decision.status != RecognitionStatus::Recognized)
                        {
                            throw std::runtime_error("到料后识别失败：" + decision.description);
                        }
                        write(
                            {{"Type", "send_intent"},
                             {"RunId", runId},
                             {"ItemId", sample.itemId},
                             {"Sequence", sequence},
                             {"Time", Timestamp()}}
                        );
                        sample.message =
                            robot.Submit(runId, sequence, decision, settings, sample.itemId, stop);
                        sample.sent = true;
                        sample.workflowState = settings.useTwinSimulation
                                                   ? "已提交沙盘，等待仿真完成"
                                                   : "已写入 TCP（未确认执行）";
                        trace.State(
                            sample.workflowState,
                            settings.requireRobotFeedback ? "Observing" : "Sent",
                            true
                        );
                        if (settings.requireRobotFeedback)
                        {
                            sample.workflowState = robot.WaitForCompletion(
                                runId,
                                sequence,
                                sample.itemId,
                                settings,
                                [&](std::string state)
                                {
                                    trace.State(
                                        state,
                                        state.ends_with("已完成") ? "Completed" : "Observing",
                                        true
                                    );
                                    write(
                                        {{"Type", "robot_state"},
                                         {"RunId", runId},
                                         {"ItemId", sample.itemId},
                                         {"Sequence", sequence},
                                         {"Time", Timestamp()},
                                         {"State", state}}
                                    );
                                    if (progress)
                                    {
                                        progress(state);
                                    }
                                },
                                stop
                            );
                        }
                    }
                }
                catch (const std::exception& error)
                {
                    fault = error.what();
                    sample.workflowState = "异常待处理（结果可能未知）：" + fault;
                }
                sample.elapsedMs =
                    std::chrono::duration<double, std::milli>(Clock::now() - started).count();
                if (triggered || !fault.empty())
                {
                    trace.State(
                        sample.workflowState,
                        !fault.empty() ? (stop.stop_requested() ? "Unknown" : "Failed")
                        : settings.requireRobotFeedback ? "Completed"
                                                        : "Sent",
                        sample.sent,
                        sample.elapsedMs
                    );
                }
                write(sample.ToJson());
                report(std::move(sample), std::move(frame));
                if (!fault.empty())
                {
                    throw std::runtime_error(fault);
                }
                next += std::chrono::duration_cast<Clock::duration>(interval);
                while (next <= Clock::now())
                {
                    next += std::chrono::duration_cast<Clock::duration>(interval);
                }
            }
            trace.Stop("人工停止，未决件结果待核对");
            write(
                {{"Type", "run_stopped"},
                 {"RunId", runId},
                 {"ItemId", arrival.ItemId()},
                 {"Time", Timestamp()},
                 {"State", "已取消，请现场确认"}}
            );
            robot.Disconnect();
        }
        catch (const FrameSequenceEnded&)
        {
            trace.Stop("图片序列已结束，未完成件待核对");
            write(
                {{"Type", "run_finished"},
                 {"RunId", runId},
                 {"Time", Timestamp()},
                 {"State", "图片序列回放结束"}}
            );
            robot.EndRun(settings, stop);
            if (progress)
            {
                progress("图片序列回放结束");
            }
        }
        catch (const std::exception& error)
        {
            trace.Stop(std::string("运行终止，结果待核对：") + error.what());
            write(
                {{"Type", "run_stopped"},
                 {"RunId", runId},
                 {"ItemId", arrival.ItemId()},
                 {"Time", Timestamp()},
                 {"State", "异常待处理"},
                 {"Error", error.what()}}
            );
            robot.Disconnect();
            throw;
        }
    }
}
