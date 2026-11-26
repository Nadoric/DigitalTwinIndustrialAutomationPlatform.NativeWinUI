#include "Core.h"

#include <Windows.h>
#include <ShlObj.h>
#include <opencv2/imgcodecs.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace DigitalTwin
{
    namespace
    {
        const std::vector<std::string> FilterNames = {
            "Gaussian",
            "Median",
            "Bilateral",
            "Mean",
            "None",
            "Sobel",
            "Scharr",
            "Prewitt",
            "Roberts",
            "Laplacian",
            "LoG"
        };
        const std::vector<std::string> EdgeNames = {
            "ThresholdContour", "Canny", "Sobel", "Scharr", "Prewitt", "Roberts", "Laplacian", "LoG"
        };
        const std::vector<std::string> SegmentNames = {"Fixed", "Range", "Otsu"};

        int EnumValue(
            const Json& json, const char* key, const std::vector<std::string>& names, int fallback
        )
        {
            if (!json.contains(key))
            {
                return fallback;
            }
            const auto& value = json.at(key);
            if (value.is_number_integer())
            {
                return value.get<int>();
            }
            const auto found = std::find(names.begin(), names.end(), value.get<std::string>());
            if (found == names.end())
            {
                throw std::invalid_argument(std::string("Unknown recipe value: ") + key);
            }
            return static_cast<int>(found - names.begin());
        }

        void WriteBytes(const fs::path& path, const std::vector<unsigned char>& bytes)
        {
            std::ofstream stream(path, std::ios::binary | std::ios::trunc);
            stream.exceptions(std::ios::badbit | std::ios::failbit);
            stream.write(
                reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size())
            );
            stream.close();
        }
    }

    std::string Utf8(const std::wstring& value)
    {
        if (value.empty())
        {
            return {};
        }
        const int length = WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            value.data(),
            static_cast<int>(value.size()),
            nullptr,
            0,
            nullptr,
            nullptr
        );
        if (length == 0)
        {
            throw std::invalid_argument("Invalid UTF-16 text");
        }
        std::string result(length, '\0');
        WideCharToMultiByte(
            CP_UTF8,
            WC_ERR_INVALID_CHARS,
            value.data(),
            static_cast<int>(value.size()),
            result.data(),
            length,
            nullptr,
            nullptr
        );
        return result;
    }

    std::wstring Wide(const std::string& value)
    {
        if (value.empty())
        {
            return {};
        }
        const int length = MultiByteToWideChar(
            CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()), nullptr, 0
        );
        if (length == 0)
        {
            throw std::invalid_argument("Invalid UTF-8 text");
        }
        std::wstring result(length, L'\0');
        MultiByteToWideChar(
            CP_UTF8,
            MB_ERR_INVALID_CHARS,
            value.data(),
            static_cast<int>(value.size()),
            result.data(),
            length
        );
        return result;
    }

    std::string NewId()
    {
        GUID id;
        if (FAILED(CoCreateGuid(&id)))
        {
            throw std::runtime_error("Unable to create product identity");
        }
        wchar_t buffer[40] = {};
        StringFromGUID2(id, buffer, 40);
        return Utf8(std::wstring(buffer + 1, 36));
    }

    std::string Timestamp()
    {
        SYSTEMTIME time;
        GetSystemTime(&time);
        char buffer[40] = {};
        sprintf_s(
            buffer,
            "%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
            time.wYear,
            time.wMonth,
            time.wDay,
            time.wHour,
            time.wMinute,
            time.wSecond,
            time.wMilliseconds
        );
        return buffer;
    }

    fs::path ApplicationData()
    {
        PWSTR directory = nullptr;
        const auto result =
            SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_DEFAULT, nullptr, &directory);
        if (FAILED(result))
        {
            throw std::runtime_error("Unable to locate LocalAppData");
        }
        fs::path path(directory);
        CoTaskMemFree(directory);
        return path / L"DigitalTwinIndustrialAutomationPlatform.NativeWinUI";
    }

    std::string ReadText(const fs::path& path, std::uintmax_t limit)
    {
        if (fs::file_size(path) > limit)
        {
            throw std::runtime_error("JSON file exceeds size limit");
        }
        std::ifstream stream(path, std::ios::binary);
        stream.exceptions(std::ios::badbit);
        if (!stream)
        {
            throw std::runtime_error("Unable to open file");
        }
        std::string result(
            (std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>()
        );
        if (result.starts_with("\xEF\xBB\xBF"))
        {
            result.erase(0, 3);
        }
        return result;
    }

    void AtomicWrite(const fs::path& path, const std::string& text)
    {
        if (path.has_parent_path())
        {
            fs::create_directories(path.parent_path());
        }
        const fs::path temporary = path.wstring() + L"." + Wide(NewId()) + L".tmp";
        const auto nativePath = [](const fs::path& input)
        {
            const auto absolute = fs::absolute(input).lexically_normal().wstring();
            if (absolute.starts_with(L"\\\\?\\"))
            {
                return absolute;
            }
            return absolute.starts_with(L"\\\\") ? L"\\\\?\\UNC\\" + absolute.substr(2)
                                                 : L"\\\\?\\" + absolute;
        };
        HANDLE file = CreateFileW(
            nativePath(temporary).c_str(),
            GENERIC_WRITE,
            0,
            nullptr,
            CREATE_NEW,
            FILE_ATTRIBUTE_NORMAL,
            nullptr
        );
        if (file == INVALID_HANDLE_VALUE)
        {
            throw std::runtime_error("Unable to create temporary file");
        }
        DWORD written = 0;
        const bool success =
            WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &written, nullptr)
            && written == text.size() && FlushFileBuffers(file);
        CloseHandle(file);
        if (!success
            || !MoveFileExW(
                nativePath(temporary).c_str(),
                nativePath(path).c_str(),
                MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH
            ))
        {
            DeleteFileW(nativePath(temporary).c_str());
            throw std::runtime_error("Unable to commit settings or index");
        }
    }

    cv::Mat ReadImage(const fs::path& path)
    {
        const auto bytes = ReadText(path, 512ULL * 1024 * 1024);
        const std::vector<unsigned char> encoded(bytes.begin(), bytes.end());
        auto image = cv::imdecode(encoded, cv::IMREAD_COLOR);
        if (image.empty())
        {
            throw std::runtime_error("Unable to decode image");
        }
        return image;
    }

    void WriteImage(const fs::path& path, const cv::Mat& image)
    {
        std::vector<unsigned char> encoded;
        if (!cv::imencode(Utf8(path.extension().wstring()), image, encoded))
        {
            throw std::runtime_error("Unable to encode image");
        }
        WriteBytes(path, encoded);
    }

    Json RecipeJson(const Settings& s)
    {
        Validate(s);
        return {
            {"Filter", FilterNames.at(s.filter)},
            {"KernelSize", s.kernel_size},
            {"Edge", EdgeNames.at(s.edge)},
            {"DerivativeKernelSize", s.derivative_kernel_size},
            {"EdgeThreshold", s.edge_threshold},
            {"CannyLow", s.canny_low},
            {"CannyHigh", s.canny_high},
            {"CloseEdgeGaps", s.close_edge_gaps != 0},
            {"EdgeClosingSize", s.edge_closing_size},
            {"Segmentation", SegmentNames.at(s.segmentation)},
            {"Threshold", s.threshold},
            {"ThresholdUpper", s.threshold_upper},
            {"Invert", s.invert != 0},
            {"Morphology", s.morphology},
            {"GaussianSigma", s.gaussian_sigma},
            {"BilateralSigmaColor", s.bilateral_sigma_color},
            {"BilateralSigmaSpace", s.bilateral_sigma_space},
            {"MinArea", s.min_area},
            {"MatchScore", s.match_score}
        };
    }

    Settings ReadRecipe(const Json& json)
    {
        if (!json.is_object())
        {
            throw std::invalid_argument("Recipe must be an object");
        }
        Settings s;
        s.filter = EnumValue(json, "Filter", FilterNames, s.filter);
        s.edge = EnumValue(json, "Edge", EdgeNames, s.edge);
        s.segmentation = EnumValue(json, "Segmentation", SegmentNames, s.segmentation);
        s.kernel_size = json.value("KernelSize", s.kernel_size);
        s.derivative_kernel_size = json.value("DerivativeKernelSize", s.derivative_kernel_size);
        s.edge_threshold = json.value("EdgeThreshold", s.edge_threshold);
        s.canny_low = json.value("CannyLow", s.canny_low);
        s.canny_high = json.value("CannyHigh", s.canny_high);
        s.close_edge_gaps = json.value("CloseEdgeGaps", false) ? 1 : 0;
        s.edge_closing_size = json.value("EdgeClosingSize", s.edge_closing_size);
        s.threshold = json.value("Threshold", s.threshold);
        s.threshold_upper = json.value("ThresholdUpper", s.threshold_upper);
        s.invert = json.value("Invert", true) ? 1 : 0;
        s.morphology = json.value("Morphology", s.morphology);
        s.gaussian_sigma = json.value("GaussianSigma", s.gaussian_sigma);
        s.bilateral_sigma_color = json.value("BilateralSigmaColor", s.bilateral_sigma_color);
        s.bilateral_sigma_space = json.value("BilateralSigmaSpace", s.bilateral_sigma_space);
        s.min_area = json.value("MinArea", s.min_area);
        s.match_score = json.value("MatchScore", s.match_score);
        Validate(s);
        return s;
    }

    void Preferences::ValidateAutomation(bool requireEndpoint) const
    {
        if ((!useTwinSimulation
             && (host.empty() || host.find_first_of("/\\ \r\n\t") != std::string::npos))
            || port < (requireEndpoint && !useTwinSimulation ? 1 : 0) || port > 65535
            || !std::isfinite(areaTolerance) || areaTolerance < 0 || areaTolerance > 100
            || !std::isfinite(perimeterTolerance) || perimeterTolerance < 0
            || perimeterTolerance > 100 || !std::isfinite(samplingHz) || samplingHz < .1
            || samplingHz > 20 || connectTimeout < 1 || connectTimeout > 60 || sendTimeout < 1
            || sendTimeout > 60 || stableFrames < 1 || stableFrames > 20 || feedbackTimeout < 1
            || feedbackTimeout > 60 || completionTimeout < 1 || completionTimeout > 600
            || (engine != "Contour" && engine != "Yolo" && engine != "YoloWithContour"))
        {
            throw std::invalid_argument(
                "Invalid robot address, tolerance, sampling rate or timeout"
            );
        }
        if (engine != "Contour")
        {
            ValidateYoloAutomation(*this, {}, false);
        }
    }

    void Preferences::Save(const fs::path& directory) const
    {
        auto processing = RecipeJson(recipe);
        processing["CameraIndex"] = cameraIndex;
        processing["CameraDeviceId"] = Utf8(cameraId);
        processing["CameraName"] = Utf8(cameraName);
        AtomicWrite(directory / L"settings.json", processing.dump(2));
        const Json automation = AutomationJson();
        AtomicWrite(directory / L"recognition-automation.json", automation.dump(2));
    }

    Preferences Preferences::Load(const fs::path& directory)
    {
        Preferences settings;
        if (fs::exists(directory / L"settings.json"))
        {
            const auto processing = Json::parse(ReadText(directory / L"settings.json"));
            settings.recipe = ReadRecipe(processing);
            settings.cameraIndex = processing.value("CameraIndex", 0);
            settings.cameraId = Wide(processing.value("CameraDeviceId", std::string()));
            settings.cameraName = Wide(processing.value("CameraName", std::string()));
        }
        if (fs::exists(directory / L"recognition-automation.json"))
        {
            const auto automation =
                Json::parse(ReadText(directory / L"recognition-automation.json"));
            settings.host = automation.value("Host", settings.host);
            settings.port = automation.value("Port", settings.port);
            settings.areaTolerance =
                automation.value("AreaTolerancePercent", settings.areaTolerance);
            settings.perimeterTolerance =
                automation.value("PerimeterTolerancePercent", settings.perimeterTolerance);
            settings.samplingHz = automation.value("SamplingHz", settings.samplingHz);
            settings.connectTimeout =
                automation.value("ConnectTimeoutSeconds", settings.connectTimeout);
            settings.sendTimeout = automation.value("SendTimeoutSeconds", settings.sendTimeout);
            settings.productDirectory =
                Wide(automation.value("ProductSaveDirectory", std::string()));
            settings.useTwinSimulation = automation.value("UseTwinSimulation", true);
            settings.useImageSequence = automation.value("UseImageSequence", false);
            settings.imageSequenceDirectory =
                Wide(automation.value("ImageSequenceDirectory", std::string()));
            settings.requireRobotFeedback = automation.value("RequireRobotFeedback", false);
            settings.stableFrames = automation.value("StableFrames", 3);
            settings.feedbackTimeout = automation.value("FeedbackTimeoutSeconds", 5);
            settings.completionTimeout = automation.value("CompletionTimeoutSeconds", 30);
            settings.engine = automation.value("Engine", std::string("Contour"));
            if (automation.contains("Yolo"))
            {
                settings.yolo.update(automation.at("Yolo"));
            }
            settings.telemetryEnabled = automation.value("TelemetryEnabled", true);
            settings.ValidateAutomation(false);
        }
        return settings;
    }

    void Product::Validate() const
    {
        GUID guid;
        const auto identifier = L"{" + Wide(id) + L"}";
        const auto wideName = Wide(name);
        if ((schemaVersion != 1 && schemaVersion != 2)
            || FAILED(CLSIDFromString(identifier.c_str(), &guid)) || IsEqualGUID(guid, GUID_NULL)
            || wideName.empty() || wideName.size() > 80
            || std::all_of(wideName.begin(), wideName.end(), iswspace)
            || std::any_of(wideName.begin(), wideName.end(), iswcntrl) || !std::isfinite(area)
            || area <= 0 || !std::isfinite(perimeter) || perimeter <= 0 || width <= 0
            || height <= 0)
        {
            throw std::invalid_argument(
                "Invalid product identity, dimensions or reference features"
            );
        }
        DigitalTwin::Validate(recipe);
    }

    Json Product::ToJson() const
    {
        Validate();
        return {
            {"SchemaVersion", schemaVersion},
            {"Id", id},
            {"Name", name},
            {"CreatedAt", createdAt},
            {"ProcessingPipeline",
             schemaVersion == 2 ? "GrayscaleBeforeFilterV1" : "LegacyColorBeforeGrayscale"},
            {"Area", area},
            {"Perimeter", perimeter},
            {"ImageWidth", width},
            {"ImageHeight", height},
            {"Recipe", RecipeJson(recipe)},
            {"OriginalImage", "original.png"},
            {"ProcessedImage", "processed.png"},
            {"BinaryImage", "binary.png"}
        };
    }

    Product LoadProduct(const fs::path& directory)
    {
        const auto json = Json::parse(ReadText(directory / L"product.json"));
        Product product;
        product.schemaVersion = json.value("SchemaVersion", 2);
        product.id = json.at("Id").get<std::string>();
        product.name = json.at("Name").get<std::string>();
        product.createdAt = json.value("CreatedAt", std::string());
        product.area = json.at("Area").get<double>();
        product.perimeter = json.at("Perimeter").get<double>();
        product.width = json.at("ImageWidth").get<int>();
        product.height = json.at("ImageHeight").get<int>();
        product.recipe = ReadRecipe(json.at("Recipe"));
        product.directory = fs::absolute(directory);
        product.Validate();
        for (const auto& entry :
             {std::pair{"OriginalImage", "original.png"},
              std::pair{"ProcessedImage", "processed.png"},
              std::pair{"BinaryImage", "binary.png"}})
        {
            if (json.value(entry.first, std::string(entry.second)) != entry.second
                || !fs::is_regular_file(directory / entry.second))
            {
                throw std::invalid_argument("Product contains missing or invalid image paths");
            }
        }
        return product;
    }

    Product SaveProduct(
        const fs::path& parent,
        const std::string& name,
        const cv::Mat& original,
        const Measurement& measurement,
        const Settings& recipe
    )
    {
        if (original.empty() || !measurement.IsSingleTarget())
        {
            throw std::invalid_argument("Product enrollment requires exactly one valid target");
        }
        // 重新测量确认样本、特征与保存配方来自同一快照。
        const auto verified = Measure(original, recipe);
        if (!verified.IsSingleTarget()
            || std::abs(verified.stats.area - measurement.stats.area) > 1e-6
            || std::abs(verified.stats.perimeter - measurement.stats.perimeter) > 1e-6)
        {
            throw std::invalid_argument("Product sample and measurement recipe do not agree");
        }
        Product product;
        product.id = NewId();
        product.name = name;
        product.createdAt = Timestamp();
        product.area = measurement.stats.area;
        product.perimeter = measurement.stats.perimeter;
        product.width = original.cols;
        product.height = original.rows;
        product.recipe = recipe;
        product.Validate();
        auto safeName = Wide(name);
        for (auto& character : safeName)
        {
            if (std::wstring(L"<>:\"/\\|?*").find(character) != std::wstring::npos)
            {
                character = L'_';
            }
        }
        product.directory =
            fs::absolute(parent) / (L"product_" + safeName + L"_" + Wide(product.id));
        const fs::path staging = product.directory.wstring() + L".staging";
        fs::create_directories(staging);
        try
        {
            WriteImage(staging / L"original.png", original);
            WriteImage(staging / L"processed.png", measurement.annotated);
            WriteImage(staging / L"binary.png", measurement.binary);
            AtomicWrite(staging / L"product.json", product.ToJson().dump(2));
            fs::rename(staging, product.directory);
        }
        catch (...)
        {
            std::error_code ignored;
            fs::remove_all(staging, ignored);
            throw;
        }
        return product;
    }

    std::vector<Product> LoadProducts(const fs::path& directory, std::vector<std::string>* errors)
    {
        if (fs::exists(directory / L"product.json"))
        {
            return {LoadProduct(directory)};
        }
        std::vector<Product> result;
        for (const auto& entry : fs::directory_iterator(directory))
        {
            if (entry.is_directory() && !entry.path().wstring().ends_with(L".staging")
                && fs::exists(entry.path() / L"product.json"))
            {
                try
                {
                    result.push_back(LoadProduct(entry.path()));
                }
                catch (const std::exception& error)
                {
                    if (!errors)
                    {
                        throw;
                    }
                    errors->push_back(
                        Utf8(entry.path().filename().wstring()) + ": " + error.what()
                    );
                }
            }
        }
        return result;
    }

    std::vector<Product> LoadIndex(const fs::path& path, std::vector<std::string>& errors)
    {
        std::vector<Product> products;
        if (!fs::exists(path))
        {
            return products;
        }
        try
        {
            for (const auto& item : Json::parse(ReadText(path)))
            {
                try
                {
                    auto product = LoadProduct(Wide(item.get<std::string>()));
                    if (std::none_of(
                            products.begin(),
                            products.end(),
                            [&](const auto& p)
                            {
                                return p.id == product.id;
                            }
                        ))
                    {
                        products.push_back(std::move(product));
                    }
                }
                catch (const std::exception& error)
                {
                    errors.push_back(error.what());
                }
            }
        }
        catch (const std::exception& error)
        {
            errors.push_back(error.what());
        }
        return products;
    }

    void SaveIndex(const fs::path& path, const std::vector<Product>& products)
    {
        auto index = Json::array();
        for (const auto& product : products)
        {
            index.push_back(Utf8(product.directory.wstring()));
        }
        AtomicWrite(path, index.dump(2));
    }
}
