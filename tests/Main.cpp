#include <WinSock2.h>
#include <WS2tcpip.h>
#include <Windows.h>

#include "Core.h"

#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <sstream>

namespace
{
    using namespace DigitalTwin;
    using namespace std::chrono_literals;

    Json checks = Json::array();

    void Check(bool condition, const std::string& name)
    {
        if (!condition)
        {
            throw std::runtime_error("Verification failed: " + name);
        }
        checks.push_back(name);
    }

    template <typename F>
    void Reject(F action, const std::string& name)
    {
        bool rejected = false;
        try
        {
            action();
        }
        catch (const std::exception&)
        {
            rejected = true;
        }
        Check(rejected, name);
    }

    class LoopbackServer
    {
      public:
        LoopbackServer()
        {
            listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (listener_ == INVALID_SOCKET
                || bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0
                || listen(listener_, 1) != 0)
            {
                throw std::runtime_error("Unable to create TCP loopback server");
            }
            int length = sizeof(address);
            getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &length);
            port = ntohs(address.sin_port);
            worker_ = std::jthread(
                [this](std::stop_token stop)
                {
                    SOCKET client = INVALID_SOCKET;
                    std::string pending;
                    while (!stop.stop_requested())
                    {
                        fd_set ready;
                        FD_ZERO(&ready);
                        FD_SET(client == INVALID_SOCKET ? listener_ : client, &ready);
                        timeval delay = {0, 50000};
                        const int selected = select(0, &ready, nullptr, nullptr, &delay);
                        if (selected <= 0)
                        {
                            continue;
                        }
                        if (client == INVALID_SOCKET)
                        {
                            client = accept(listener_, nullptr, nullptr);
                            continue;
                        }
                        char buffer[1024];
                        const int count = recv(client, buffer, sizeof(buffer), 0);
                        if (count <= 0)
                        {
                            break;
                        }
                        pending.append(buffer, count);
                        for (auto newline = pending.find('\n'); newline != std::string::npos;
                             newline = pending.find('\n'))
                        {
                            std::lock_guard lock(mutex_);
                            messages_.push_back(pending.substr(0, newline));
                            pending.erase(0, newline + 1);
                        }
                    }
                    if (client != INVALID_SOCKET)
                    {
                        shutdown(client, SD_BOTH);
                        closesocket(client);
                    }
                }
            );
        }

        ~LoopbackServer()
        {
            Stop();
            closesocket(listener_);
        }

        void Stop()
        {
            worker_.request_stop();
            if (worker_.joinable())
            {
                worker_.join();
            }
        }

        std::vector<std::string> Messages()
        {
            std::lock_guard lock(mutex_);
            return messages_;
        }

        int port = 0;

      private:
        SOCKET listener_ = INVALID_SOCKET;
        std::jthread worker_;
        std::mutex mutex_;
        std::vector<std::string> messages_;
    };

    void Verify(const fs::path& directory)
    {
        fs::create_directories(directory);
        Settings settings;
        settings.filter = 4;
        settings.min_area = 100;
        cv::Mat image(240, 320, CV_8UC3, cv::Scalar::all(240));
        cv::rectangle(image, cv::Rect(80, 60, 100, 80), cv::Scalar::all(20), -1);
        const auto original = image.clone();
        Check(
            CameraIdentity(L"dshow:@device:pnp:\\\\?\\USB#VID_1234#A#{1234}")
                == CameraIdentity(L"USB\\VID_1234\\A"),
            "historical camera identifiers normalize consistently"
        );
        Check(
            IsCameraCandidate(L"Basler acA industrial device", L"USB"),
            "industrial vendor camera candidates"
        );
        Check(!IsCameraCandidate(L"USB keyboard", L"HID"), "unrelated USB devices excluded");
        const auto measured = Measure(image, settings);
        Check(measured.IsSingleTarget(), "single target accepted");
        Check(measured.stats.area == 99 * 79, "contour area matches OpenCV geometry");
        Check(
            std::abs(measured.stats.perimeter - 2 * (99 + 79)) < 1e-8,
            "closed perimeter matches OpenCV geometry"
        );
        Check(cv::norm(image, original, cv::NORM_INF) == 0, "measurement preserves source pixels");

        for (int operation = 0; operation <= 10; ++operation)
        {
            const auto templ = image(cv::Rect(70, 50, 50, 50)).clone();
            const auto result = Process(image, static_cast<Operation>(operation), settings, templ);
            Check(!result.image.empty(), "image operation " + std::to_string(operation));
            if (operation == 6)
            {
                Check(
                    result.stats.score > .999 && result.stats.count == 1, "textured template match"
                );
            }
            if (operation == 8)
            {
                Check(
                    result.stats.pixel_count == static_cast<std::int64_t>(image.total())
                        && result.stats.mean > 0,
                    "histogram statistics cover every pixel"
                );
            }
        }
        for (int filter = 0; filter <= 10; ++filter)
        {
            auto recipe = settings;
            recipe.filter = filter;
            const auto result = Process(image, Operation::Filter, recipe);
            Check(
                result.image.channels() == 1, "grayscale before filter " + std::to_string(filter)
            );
        }
        for (int edge = 0; edge <= 7; ++edge)
        {
            auto recipe = settings;
            recipe.edge = edge;
            recipe.close_edge_gaps = 1;
            const auto result = Process(image, Operation::Edges, recipe);
            Check(result.image.type() == CV_8UC1, "binary edge source " + std::to_string(edge));
        }
        cv::Mat colored(80, 100, CV_8UC3);
        cv::RNG random(12345);
        random.fill(colored, cv::RNG::UNIFORM, 0, 255);
        cv::Mat gray;
        cv::Mat expected;
        cv::cvtColor(colored, gray, cv::COLOR_BGR2GRAY);
        auto bilateral = settings;
        bilateral.filter = 2;
        cv::bilateralFilter(
            gray,
            expected,
            bilateral.kernel_size,
            bilateral.bilateral_sigma_color,
            bilateral.bilateral_sigma_space
        );
        Check(
            cv::norm(Process(colored, Operation::Filter, bilateral).image, expected, cv::NORM_INF)
                == 0,
            "nonlinear bilateral filter preserves grayscale-first pipeline"
        );
        for (int segmentation = 0; segmentation <= 2; ++segmentation)
        {
            auto recipe = settings;
            recipe.segmentation = segmentation;
            Check(
                !Process(image, Operation::Segment, recipe).image.empty(),
                "segmentation " + std::to_string(segmentation)
            );
        }
        for (int morphology = 0; morphology <= 3; ++morphology)
        {
            auto recipe = settings;
            recipe.morphology = morphology;
            Check(
                !Process(image, Operation::Morphology, recipe).image.empty(),
                "morphology " + std::to_string(morphology)
            );
        }
        auto invalid = settings;
        invalid.kernel_size = 4;
        Reject(
            [&]
            {
                Measure(image, invalid);
            },
            "even kernel rejected"
        );
        invalid = settings;
        invalid.min_area = std::numeric_limits<double>::quiet_NaN();
        Reject(
            [&]
            {
                Measure(image, invalid);
            },
            "NaN area rejected"
        );
        invalid = settings;
        invalid.segmentation = 1;
        invalid.threshold_upper = 5;
        Reject(
            [&]
            {
                Measure(image, invalid);
            },
            "reversed threshold interval rejected"
        );
        Reject(
            [&]
            {
                Measure({}, settings);
            },
            "empty image rejected"
        );
        Reject(
            [&]
            {
                Process(image, Operation::Match, settings, cv::Mat(20, 20, CV_8UC1, cv::Scalar(1)));
            },
            "constant template rejected"
        );
        Reject(
            [&]
            {
                Process(
                    image, Operation::Match, settings, cv::Mat(500, 500, CV_8UC1, cv::Scalar(1))
                );
            },
            "oversized template rejected"
        );
        Reject(
            [&]
            {
                RelativeError(1, 0);
            },
            "nonpositive reference rejected"
        );
        Check(RelativeError(105, 100) == 5, "relative feature error is percentage");

        const auto imagePath = directory / L"中文图像路径.png";
        WriteImage(imagePath, image);
        Check(
            cv::norm(ReadImage(imagePath), image, cv::NORM_INF) == 0,
            "Unicode image lossless roundtrip"
        );
        const auto roi = image(cv::Rect(10, 10, 200, 100));
        WriteImage(directory / L"roi.png", roi);
        Check(ReadImage(directory / L"roi.png").size() == roi.size(), "noncontiguous ROI encoding");
        const auto product = SaveProduct(directory, Utf8(L"中文产品 A"), image, measured, settings);
        const auto loaded = LoadProduct(product.directory);
        Check(
            loaded.id == product.id && loaded.name == product.name && loaded.area == product.area,
            "product JSON and sample files roundtrip"
        );
        Check(
            RecipeJson(ReadRecipe(RecipeJson(settings))) == RecipeJson(settings),
            "all recipe fields roundtrip"
        );
        auto historicalJson = product.ToJson();
        historicalJson["Recipe"]["Filter"] = "None";
        historicalJson["Recipe"]["Edge"] = "ThresholdContour";
        Check(
            ReadRecipe(historicalJson["Recipe"]).filter == 4, "historical string enum compatibility"
        );
        Check(
            Json::parse(historicalJson.dump(-1, ' ', true))["Name"] == product.name,
            "historical escaped Chinese JSON compatibility"
        );
        auto malicious = historicalJson;
        malicious["OriginalImage"] = "../outside.png";
        AtomicWrite(product.directory / L"product.json", malicious.dump());
        Reject(
            [&]
            {
                LoadProduct(product.directory);
            },
            "archive image path traversal rejected"
        );
        AtomicWrite(product.directory / L"product.json", product.ToJson().dump());
        SaveIndex(directory / L"product-library.json", {product, product});
        std::vector<std::string> errors;
        Check(
            LoadIndex(directory / L"product-library.json", errors).size() == 1,
            "index identity deduplication"
        );
        Check(errors.empty(), "valid index contains no load errors");
        AtomicWrite(directory / L"bad-index.json", Json::array({"Z:/missing/product"}).dump());
        Check(
            LoadIndex(directory / L"bad-index.json", errors).empty() && errors.size() == 1,
            "damaged index entries reported"
        );
        auto staleMeasurement = measured;
        staleMeasurement.stats.area += 1;
        Reject(
            [&]
            {
                SaveProduct(directory, "stale", image, staleMeasurement, settings);
            },
            "enrollment rejects measurement from a different snapshot"
        );

        Preferences preferences;
        preferences.useTwinSimulation = false;
        preferences.recipe = settings;
        preferences.host = "127.0.0.1";
        preferences.port = 5000;
        preferences.cameraId = L"设备稳定标识";
        preferences.cameraName = L"测试相机";
        preferences.productDirectory = directory;
        preferences.Save(directory / L"settings");
        const auto restored = Preferences::Load(directory / L"settings");
        Check(
            restored.cameraId == preferences.cameraId && restored.host == preferences.host
                && RecipeJson(restored.recipe) == RecipeJson(settings),
            "settings and automation roundtrip"
        );

        const auto recognized = Recognize(image, {product}, 0, 0);
        Check(recognized.status == RecognitionStatus::Recognized, "unique matching target");
        auto other = product;
        other.id = NewId();
        Check(
            Recognize(image, {product, other}, 5, 5).status == RecognitionStatus::Ambiguous,
            "duplicate shape rejected as ambiguous"
        );
        other = product;
        other.area *= 2;
        Check(
            Recognize(image, {other}, 5, 5).status == RecognitionStatus::NoMatch,
            "feature mismatch rejected"
        );
        other = product;
        other.width += 1;
        Check(
            Recognize(image, {other}, 5, 5).status == RecognitionStatus::ResolutionMismatch,
            "resolution mismatch rejected"
        );
        cv::Mat empty(image.size(), image.type(), cv::Scalar::all(240));
        Check(
            Recognize(empty, {product}, 5, 5).status == RecognitionStatus::InvalidTarget,
            "empty scene rejected"
        );
        auto multiple = image.clone();
        cv::rectangle(multiple, cv::Rect(210, 140, 50, 50), cv::Scalar::all(20), -1);
        Check(
            Recognize(multiple, {product}, 5, 5).status == RecognitionStatus::InvalidTarget,
            "multiple targets rejected"
        );
        other = product;
        other.schemaVersion = 1;
        Reject(
            [&]
            {
                Recognize(image, {other}, 5, 5);
            },
            "legacy pipeline requires reenrollment"
        );
        std::stop_source cancelled;
        cancelled.request_stop();
        Reject(
            [&]
            {
                Recognize(image, {product}, 5, 5, cancelled.get_token());
            },
            "recognition cancellation"
        );
        const auto message = Json::parse(RobotMessage(NewId(), 12, recognized));
        auto forged = recognized;
        forged.area = std::numeric_limits<double>::quiet_NaN();
        Reject(
            [&]
            {
                RobotMessage(NewId(), 1, forged);
            },
            "nonfinite feature cannot enter TCP JSON"
        );
        Check(
            message["productType"] == product.name && message["sequence"] == 12
                && message["type"] == "product_recognized" && message["version"] == 1,
            "robot protocol v1 and Unicode payload"
        );
        other = product;
        const auto refused = Recognize(image, {product, other}, 5, 5);
        Reject(
            [&]
            {
                RobotMessage(NewId(), 1, refused);
            },
            "nonunique results cannot generate robot payload"
        );

        RobotClient robot;
        LoopbackServer server;
        preferences.port = server.port;
        preferences.samplingHz = 20;
        robot.Connect(preferences);
        Check(robot.IsConnected(), "Winsock TCP loopback connection");
        const auto sent = robot.Send(NewId(), 12, recognized, 2);
        Check(
            Json::parse(sent)["productId"] == product.id,
            "actual TCP send returns exact protocol payload"
        );
        std::stop_source stop;
        int sampleCount = 0;
        RunAutomatic(
            [&]
            {
                return sampleCount == 0 ? empty.clone() : image.clone();
            },
            {product},
            preferences,
            robot,
            directory / L"run.jsonl",
            [&](AutomaticSample sample, cv::Mat frame)
            {
                ++sampleCount;
                Check(!frame.empty(), "automatic callback retains captured frame");
                Check(sample.sent == (sampleCount > 1), "automatic sending requires unique match");
                if (sampleCount == 3)
                {
                    stop.request_stop();
                }
            },
            stop.get_token()
        );
        const auto countAtStop = server.Messages().size();
        for (int attempt = 0; attempt < 100 && server.Messages().size() < 3; ++attempt)
        {
            std::this_thread::sleep_for(10ms);
        }
        const auto messages = server.Messages();
        Check(messages.size() == 3, "invalid automatic frame sends no TCP message");
        Check(
            Json::parse(messages[1])["sequence"] == 2 && Json::parse(messages[2])["sequence"] == 3,
            "automatic sequence preserves gaps for rejected samples"
        );
        std::istringstream log(ReadText(directory / L"run.jsonl"));
        std::string line;
        int lines = 0;
        while (std::getline(log, line))
        {
            Check(Json::parse(line)["Sequence"] == ++lines, "each completed sample is logged");
        }
        Check(lines == 3, "all automatic samples flushed before return");
        std::this_thread::sleep_for(100ms);
        Check(server.Messages().size() == messages.size(), "no TCP sends after automatic stop");
        server.Stop();
        for (int attempt = 0; attempt < 100 && robot.IsConnected(); ++attempt)
        {
            std::this_thread::sleep_for(10ms);
        }
        Check(!robot.IsConnected(), "remote EOF updates robot connection state");
        Reject(
            [&]
            {
                robot.Send(NewId(), 1, recognized, 1);
            },
            "send after disconnect rejected without retry"
        );
        Check(countAtStop <= 3, "bounded automatic message count");
    }
}

DigitalTwin::Json VerifyParity(const DigitalTwin::fs::path& directory);

int wmain()
{
    using namespace DigitalTwin;
    SetConsoleOutputCP(CP_UTF8);
    wchar_t executable[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, executable, MAX_PATH);
    const auto verification =
        fs::path(executable).parent_path().parent_path().parent_path() / L"verification-cpp";
    Json report = {{"passed", false}, {"opencv", CV_VERSION}, {"language", "C++20"}};
    try
    {
        Verify(verification / (L"core-" + Wide(NewId())));
        for (const auto& check : VerifyParity(verification / (L"parity-" + Wide(NewId()))))
        {
            checks.push_back(check);
        }
        report["passed"] = true;
    }
    catch (const std::exception& error)
    {
        report["error"] = error.what();
        std::cerr << error.what() << '\n';
    }
    report["checks"] = checks;
    report["checkCount"] = checks.size();
    AtomicWrite(verification / L"core-verification-report.json", report.dump(2));
    std::cout << "C++ verification: " << checks.size() << " checks; passed=" << report["passed"]
              << '\n';
    return report["passed"].get<bool>() ? 0 : 1;
}
