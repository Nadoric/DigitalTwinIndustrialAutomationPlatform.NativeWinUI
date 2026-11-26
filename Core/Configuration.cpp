#include "Core.h"

#include <Windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>

namespace DigitalTwin
{
    fs::path ExecutableDirectory()
    {
        std::wstring buffer(32768, L'\0');
        const auto length =
            GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (!length || length >= buffer.size())
        {
            throw std::runtime_error("无法定位程序目录");
        }
        buffer.resize(length);
        return fs::path(buffer).parent_path();
    }

    std::string Sha256(const std::string& bytes)
    {
        BCRYPT_ALG_HANDLE algorithm = nullptr;
        BCRYPT_HASH_HANDLE hash = nullptr;
        const auto check = [](NTSTATUS status)
        {
            if (status < 0)
            {
                throw std::runtime_error("SHA-256 计算失败");
            }
        };
        try
        {
            check(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0));
            DWORD size = 0;
            DWORD returned = 0;
            check(BCryptGetProperty(
                algorithm,
                BCRYPT_OBJECT_LENGTH,
                reinterpret_cast<PUCHAR>(&size),
                sizeof(size),
                &returned,
                0
            ));
            std::vector<unsigned char> object(size);
            check(BCryptCreateHash(algorithm, &hash, object.data(), size, nullptr, 0, 0));
            check(BCryptHashData(
                hash,
                reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),
                static_cast<ULONG>(bytes.size()),
                0
            ));
            unsigned char digest[32] = {};
            check(BCryptFinishHash(hash, digest, sizeof(digest), 0));
            BCryptDestroyHash(hash);
            hash = nullptr;
            BCryptCloseAlgorithmProvider(algorithm, 0);
            algorithm = nullptr;
            std::ostringstream text;
            text << std::uppercase << std::hex << std::setfill('0');
            for (const auto value : digest)
            {
                text << std::setw(2) << static_cast<unsigned int>(value);
            }
            return text.str();
        }
        catch (...)
        {
            if (hash)
            {
                BCryptDestroyHash(hash);
            }
            if (algorithm)
            {
                BCryptCloseAlgorithmProvider(algorithm, 0);
            }
            throw;
        }
    }

    Json DefaultYoloModel()
    {
        return {
            {"ModelPath", Utf8((ExecutableDirectory() / L"models/yolo26n.onnx").wstring())},
            {"LabelsPath", Utf8((ExecutableDirectory() / L"models/yolo26n.names.txt").wstring())},
            {"InputSize", 640},
            {"Task", 0},
            {"Confidence", .25},
            {"Iou", .5}
        };
    }

    Json DefaultYoloAutomation()
    {
        return {
            {"Model", DefaultYoloModel()},
            {"Mappings", Json::array()},
            {"InferenceHz", 5.0},
            {"RoiX", 0.0},
            {"RoiY", 0.0},
            {"RoiWidth", 1.0},
            {"RoiHeight", 1.0},
            {"TrackIou", .3},
            {"MissingFrames", 2},
            {"ExpectedModelSha256", ""},
            {"ExpectedLabelsSha256", ""}
        };
    }

    void ValidateYoloModel(const Json& model, bool requireFiles)
    {
        const auto path = fs::path(Wide(model.at("ModelPath").get<std::string>()));
        auto extension = path.extension().wstring();
        std::transform(extension.begin(), extension.end(), extension.begin(), towlower);
        const auto size = model.at("InputSize").get<int>();
        const auto task = model.at("Task").get<int>();
        const auto confidence = model.at("Confidence").get<double>();
        const auto iou = model.at("Iou").get<double>();
        if (path.empty() || extension != L".onnx" || size < 32 || size > 2048 || size % 32
            || task < 0 || task > 6 || !std::isfinite(confidence) || confidence <= 0
            || confidence > 1 || !std::isfinite(iou) || iou <= 0 || iou > 1)
        {
            throw std::invalid_argument(
                "YOLO 参数无效：ONNX 模型、32～2048 的 32 倍数输入、(0,1] 阈值"
            );
        }
        const auto labels = model.value("LabelsPath", std::string());
        if (requireFiles
            && (!fs::is_regular_file(path)
                || (!labels.empty() && !fs::is_regular_file(fs::path(Wide(labels))))))
        {
            throw std::invalid_argument("找不到模型或类别表，请在 YOLO 参数页选择有效文件");
        }
    }

    void ValidateYoloAutomation(
        const Preferences& settings, const std::vector<Product>& products, bool requireFiles
    )
    {
        const auto& options = settings.yolo;
        ValidateYoloModel(options.at("Model"), requireFiles);
        const auto finite = [&](const char* key, double minimum, double maximum)
        {
            const double value = options.at(key).get<double>();
            return std::isfinite(value) && value >= minimum && value <= maximum;
        };
        const int missing = options.at("MissingFrames").get<int>();
        if (!finite("InferenceHz", .1, 20) || !finite("TrackIou", .000001, 1)
            || !finite("RoiX", 0, 1) || !finite("RoiY", 0, 1) || !finite("RoiWidth", .000001, 1)
            || !finite("RoiHeight", .000001, 1) || missing < 0 || missing > 20
            || options.at("RoiX").get<double>() + options.at("RoiWidth").get<double>() > 1
            || options.at("RoiY").get<double>() + options.at("RoiHeight").get<double>() > 1
            || options.at("Model").at("Task").get<int>() >= 5)
        {
            throw std::invalid_argument("自动 YOLO 需要目标框任务、有效 ROI、频率与轨迹参数");
        }
        std::set<int> classes;
        for (const auto& mapping : options.at("Mappings"))
        {
            const int id = mapping.at("ClassId").get<int>();
            const auto product = mapping.at("ProductId").get<std::string>();
            if (id < 0 || id > 65535 || !classes.insert(id).second || product.empty()
                || (requireFiles
                    && std::none_of(
                        products.begin(),
                        products.end(),
                        [&](const Product& p)
                        {
                            return p.id == product;
                        }
                    )))
            {
                throw std::invalid_argument("类别不能重复映射，映射产品必须在当前产品库中");
            }
        }
        if (requireFiles && classes.empty())
        {
            throw std::invalid_argument("请至少添加一个类别到产品的映射");
        }
    }

    Json Preferences::AutomationJson() const
    {
        return {
            {"Host", host},
            {"Port", port},
            {"AreaTolerancePercent", areaTolerance},
            {"PerimeterTolerancePercent", perimeterTolerance},
            {"SamplingHz", samplingHz},
            {"ConnectTimeoutSeconds", connectTimeout},
            {"SendTimeoutSeconds", sendTimeout},
            {"ProductSaveDirectory", Utf8(productDirectory.wstring())},
            {"UseTwinSimulation", useTwinSimulation},
            {"UseImageSequence", useImageSequence},
            {"ImageSequenceDirectory", Utf8(imageSequenceDirectory.wstring())},
            {"RequireRobotFeedback", requireRobotFeedback},
            {"StableFrames", stableFrames},
            {"FeedbackTimeoutSeconds", feedbackTimeout},
            {"CompletionTimeoutSeconds", completionTimeout},
            {"Engine", engine},
            {"Yolo", yolo},
            {"TelemetryEnabled", telemetryEnabled}
        };
    }

    Json DefaultHistorySettings()
    {
        return {{"SaveImages", true}, {"RetentionDays", 30}, {"ImageLimitMb", 512}};
    }

    void ValidateHistorySettings(const Json& settings)
    {
        const int days = settings.at("RetentionDays").get<int>();
        const int capacity = settings.at("ImageLimitMb").get<int>();
        settings.at("SaveImages").get<bool>();
        if (days < 1 || days > 3650 || capacity < 1 || capacity > 102400)
        {
            throw std::invalid_argument("图片保留天数为 1～3650，容量为 1～102400 MB");
        }
    }
}
