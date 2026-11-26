#include "Core.h"
#include "inference.h"
#include "yolo_draw.hpp"

#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <sstream>

namespace DigitalTwin
{
    struct YoloSession::Impl
    {
        std::unique_ptr<yolo::Predictor> predictor;
        Json metadata;
        std::mutex mutex;
    };

    YoloSession::YoloSession(const Json& settings) : impl_(std::make_unique<Impl>())
    {
        ValidateYoloModel(settings);
        const auto bytes =
            ReadText(Wide(settings.at("ModelPath").get<std::string>()), 512ULL * 1024 * 1024);
        const auto labelsPath = settings.value("LabelsPath", std::string());
        const auto labels = labelsPath.empty() ? std::string() : ReadText(Wide(labelsPath));
        yolo::Config config;
        config.model_bytes.assign(bytes.begin(), bytes.end());
        config.imgsz = settings.at("InputSize").get<int>();
        config.conf = settings.at("Confidence").get<float>();
        config.iou = settings.at("Iou").get<float>();
        const int task = settings.at("Task").get<int>();
        config.task = task == 0 ? yolo::Task::Unknown : static_cast<yolo::Task>(task - 1);
        if (!labels.empty())
        {
            std::istringstream input(labels);
            std::string line;
            while (std::getline(input, line))
            {
                if (!line.empty() && line.back() == '\r')
                {
                    line.pop_back();
                }
                config.names.push_back(line);
            }
        }
        impl_->predictor = std::make_unique<yolo::Predictor>(config);
        if (impl_->predictor->task() == yolo::Task::Unknown)
        {
            throw std::invalid_argument("无法判断模型任务，请明确选择 YOLO 任务");
        }
        impl_->metadata = {
            {"ModelPath", settings.at("ModelPath")},
            {"Settings", settings},
            {"ModelSha256", Sha256(bytes)},
            {"LabelsSha256", Sha256(labels)}
        };
    }

    YoloSession::~YoloSession() = default;

    const Json& YoloSession::Metadata() const
    {
        return impl_->metadata;
    }

    YoloResult YoloSession::Predict(const cv::Mat& source)
    {
        std::unique_lock lock(impl_->mutex, std::try_to_lock);
        if (!lock.owns_lock())
        {
            throw std::logic_error("同一 YOLO 会话不能并发推理");
        }
        if (source.empty() || source.depth() != CV_8U
            || (source.channels() != 1 && source.channels() != 3 && source.channels() != 4))
        {
            throw std::invalid_argument("YOLO 输入须为八位灰度、BGR 或 BGRA 图像");
        }
        YoloResult result;
        if (source.channels() == 3)
        {
            result.image = source.clone();
        }
        else
        {
            cv::cvtColor(
                source,
                result.image,
                source.channels() == 1 ? cv::COLOR_GRAY2BGR : cv::COLOR_BGRA2BGR
            );
        }
        cv::Mat semantic;
        const auto predictions = impl_->predictor->predict(result.image, semantic);
        const auto task = impl_->predictor->task();
        result.report = {{"Task", yolo::TaskName(task)}, {"Detections", Json::array()}};
        int classificationY = 28;
        for (const auto& prediction : predictions)
        {
            if (prediction.class_id < 0 || !std::isfinite(prediction.confidence)
                || !std::isfinite(prediction.angle))
            {
                throw std::runtime_error("YOLO 返回无效数值");
            }
            const auto& names = impl_->predictor->names();
            const auto name = prediction.class_id < static_cast<int>(names.size())
                                  ? names[prediction.class_id]
                                  : std::to_string(prediction.class_id);
            const auto label = yolo::Label(name, prediction.confidence);
            const auto box = task == yolo::Task::Obb
                                 ? prediction.box
                                 : prediction.box & cv::Rect(0, 0, source.cols, source.rows);
            if (!prediction.mask.empty())
            {
                yolo::DrawMask(result.image, prediction.mask, prediction.class_id);
            }
            if (!prediction.keypoints.empty())
            {
                yolo::DrawPose(result.image, prediction.keypoints, prediction.keypoint_scores);
            }
            if (task == yolo::Task::Classify)
            {
                cv::putText(
                    result.image,
                    label,
                    {12, classificationY},
                    cv::FONT_HERSHEY_SIMPLEX,
                    .7,
                    {0, 255, 0},
                    2,
                    cv::LINE_AA
                );
                classificationY += 28;
            }
            else if (task == yolo::Task::Obb)
            {
                const cv::RotatedRect rotated(
                    cv::Point2f(box.x + box.width * .5f, box.y + box.height * .5f),
                    cv::Size2f(static_cast<float>(box.width), static_cast<float>(box.height)),
                    prediction.angle * 180.0f / static_cast<float>(CV_PI)
                );
                yolo::DrawObb(result.image, rotated, label, prediction.class_id);
            }
            else if (!box.empty())
            {
                yolo::DrawBox(result.image, box, label, prediction.class_id);
            }
            Json points = Json::array();
            for (std::size_t index = 0; index < prediction.keypoints.size(); ++index)
            {
                points.push_back(
                    {{"X", prediction.keypoints[index].x},
                     {"Y", prediction.keypoints[index].y},
                     {"Confidence", prediction.keypoint_scores.at(index)}}
                );
            }
            result.report["Detections"].push_back(
                {{"ClassId", prediction.class_id},
                 {"Name", name},
                 {"Confidence", prediction.confidence},
                 {"X", box.x},
                 {"Y", box.y},
                 {"Width", box.width},
                 {"Height", box.height},
                 {"Angle", prediction.angle},
                 {"Keypoints", points}}
            );
        }
        if (task == yolo::Task::Semantic)
        {
            yolo::DrawSemantic(result.image, semantic);
        }
        return result;
    }

    DetectionTracker::DetectionTracker(double minimumIou, int missingFrames)
        : minimumIou_(minimumIou), missingFrames_(missingFrames)
    {
    }

    std::size_t DetectionTracker::ActiveCount() const
    {
        return tracks_.size();
    }

    Json DetectionTracker::Update(const Json& detections)
    {
        if (detections.size() > 128)
        {
            throw std::runtime_error("分拣区域目标超过 128 个");
        }
        std::vector<std::tuple<double, std::size_t, std::size_t>> matches;
        const auto iou = [](const Json& a, const Json& b)
        {
            const auto edge = [](const Json& d, const char* key)
            {
                return d.at(key).get<double>();
            };
            const double width = std::max(
                0.0,
                std::min(edge(a, "X") + edge(a, "Width"), edge(b, "X") + edge(b, "Width"))
                    - std::max(edge(a, "X"), edge(b, "X"))
            );
            const double height = std::max(
                0.0,
                std::min(edge(a, "Y") + edge(a, "Height"), edge(b, "Y") + edge(b, "Height"))
                    - std::max(edge(a, "Y"), edge(b, "Y"))
            );
            const double intersection = width * height;
            const double area = edge(a, "Width") * edge(a, "Height")
                                + edge(b, "Width") * edge(b, "Height") - intersection;
            return area > 0 ? intersection / area : 0;
        };
        for (std::size_t track = 0; track < tracks_.size(); ++track)
        {
            for (std::size_t index = 0; index < detections.size(); ++index)
            {
                const auto score = iou(tracks_[track].detection, detections[index]);
                if (score >= minimumIou_)
                {
                    matches.emplace_back(score, track, index);
                }
            }
        }
        std::sort(matches.begin(), matches.end(), std::greater<>());
        std::set<std::size_t> used;
        std::map<std::size_t, std::int64_t> assigned;
        for (const auto& [score, track, index] : matches)
        {
            if (!used.contains(track) && !assigned.contains(index))
            {
                used.insert(track);
                assigned[index] = tracks_[track].id;
                tracks_[track].detection = detections[index];
                tracks_[track].missed = 0;
            }
        }
        for (std::size_t index = 0; index < tracks_.size(); ++index)
        {
            if (!used.contains(index))
            {
                ++tracks_[index].missed;
            }
        }
        std::erase_if(
            tracks_,
            [&](const auto& track)
            {
                return track.missed > missingFrames_;
            }
        );
        auto result = Json::array();
        for (std::size_t index = 0; index < detections.size(); ++index)
        {
            if (!assigned.contains(index))
            {
                assigned[index] = ++next_;
                tracks_.push_back({next_, detections[index], 0});
            }
            result.push_back({{"TrackId", assigned[index]}, {"Detection", detections[index]}});
        }
        if (tracks_.size() > 128)
        {
            throw std::runtime_error("保留轨迹超过 128 条");
        }
        return result;
    }

    Decision EvaluateYolo(
        const cv::Mat& source,
        const YoloResult& result,
        const Preferences& settings,
        const std::vector<Product>& products,
        DetectionTracker& tracker,
        std::stop_token stop
    )
    {
        const auto task = result.report.at("Task").get<std::string>();
        if (task != "detect" && task != "segment" && task != "pose" && task != "obb")
        {
            throw std::invalid_argument("自动分拣要求具有目标框的模型");
        }
        const auto& options = settings.yolo;
        const double left = options.at("RoiX").get<double>() * source.cols;
        const double top = options.at("RoiY").get<double>() * source.rows;
        const double right = left + options.at("RoiWidth").get<double>() * source.cols;
        const double bottom = top + options.at("RoiHeight").get<double>() * source.rows;
        Json candidates = Json::array();
        for (const auto& detection : result.report.at("Detections"))
        {
            const double confidence = detection.at("Confidence").get<double>();
            const int x = detection.at("X").get<int>();
            const int y = detection.at("Y").get<int>();
            const int width = detection.at("Width").get<int>();
            const int height = detection.at("Height").get<int>();
            if (!std::isfinite(confidence) || confidence < 0 || confidence > 1 || width <= 0
                || height <= 0)
            {
                throw std::runtime_error("模型返回无效的目标框");
            }
            if (confidence >= options.at("Model").at("Confidence").get<double>() && x < right
                && y<bottom&& static_cast<double>(x) + width> left
                && static_cast<double>(y) + height > top)
            {
                candidates.push_back(detection);
            }
        }
        const auto targets = tracker.Update(candidates);
        Decision decision;
        decision.status = RecognitionStatus::InvalidTarget;
        decision.hasGeometry = false;
        decision.description = "区域内无唯一目标或仍有未离场轨迹";
        decision.isEmpty = tracker.ActiveCount() == 0;
        if (targets.size() == 1 && tracker.ActiveCount() == 1)
        {
            const auto& detection = targets.front().at("Detection");
            std::string productId;
            for (const auto& mapping : options.at("Mappings"))
            {
                if (mapping.at("ClassId") == detection.at("ClassId"))
                {
                    productId = mapping.at("ProductId").get<std::string>();
                }
            }
            const auto found = std::find_if(
                products.begin(),
                products.end(),
                [&](const Product& p)
                {
                    return p.id == productId;
                }
            );
            if (detection.at("X").get<double>() < left || detection.at("Y").get<double>() < top
                || detection.at("X").get<double>() + detection.at("Width").get<double>() > right
                || detection.at("Y").get<double>() + detection.at("Height").get<double>() > bottom)
            {
                decision.description = "目标跨越分拣区域边界，请完整进入区域";
            }
            else if (found == products.end())
            {
                decision.status = RecognitionStatus::NoMatch;
                decision.description = "YOLO 类别尚未映射产品";
            }
            else if (settings.engine == "YoloWithContour")
            {
                decision = Recognize(
                    source, {*found}, settings.areaTolerance, settings.perimeterTolerance, stop
                );
                decision.description = "YOLO＋轮廓复核：" + decision.description;
                decision.isEmpty = false;
            }
            else
            {
                decision.status = RecognitionStatus::Recognized;
                decision.product = *found;
                decision.description =
                    "YOLO：" + found->name + " · 置信度 " + detection.at("Confidence").dump();
            }
        }
        decision.method = settings.engine;
        decision.yoloEvidence = {
            {"Task", task},
            {"SelectedTrackId",
             targets.size() == 1 ? targets.front().at("TrackId") : Json(nullptr)},
            {"Targets", targets}
        };
        decision.display = result.image.clone();
        return decision;
    }
}
