#include <WinSock2.h>
#include <Windows.h>
#include "Core.h"

#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <fstream>
#include <sstream>

namespace
{
    using namespace DigitalTwin;
    using namespace std::chrono_literals;

    class TcpPeer
    {
      public:
        explicit TcpPeer(std::function<std::vector<Json>(const Json&)> reply)
            : reply_(std::move(reply))
        {
            listener_ = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            sockaddr_in address = {};
            address.sin_family = AF_INET;
            address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            if (bind(listener_, reinterpret_cast<sockaddr*>(&address), sizeof(address))
                || listen(listener_, 1))
            {
                throw std::runtime_error("Parity TCP listener failed");
            }
            int length = sizeof(address);
            getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &length);
            port = ntohs(address.sin_port);
            worker_ = std::jthread(
                [this](std::stop_token stop)
                {
                    SOCKET client = INVALID_SOCKET;
                    std::string pending;
                    try
                    {
                        while (!stop.stop_requested())
                        {
                            fd_set ready;
                            FD_ZERO(&ready);
                            FD_SET(client == INVALID_SOCKET ? listener_ : client, &ready);
                            timeval timeout = {0, 20000};
                            if (select(0, &ready, nullptr, nullptr, &timeout) <= 0)
                            {
                                continue;
                            }
                            if (client == INVALID_SOCKET)
                            {
                                client = accept(listener_, nullptr, nullptr);
                                DWORD bounded = 2000;
                                setsockopt(
                                    client,
                                    SOL_SOCKET,
                                    SO_SNDTIMEO,
                                    reinterpret_cast<char*>(&bounded),
                                    sizeof(bounded)
                                );
                                continue;
                            }
                            char buffer[4096];
                            const int count = recv(client, buffer, sizeof(buffer), 0);
                            if (count <= 0)
                            {
                                break;
                            }
                            pending.append(buffer, count);
                            for (auto newline = pending.find('\n'); newline != std::string::npos;
                                 newline = pending.find('\n'))
                            {
                                const auto request = Json::parse(pending.substr(0, newline));
                                pending.erase(0, newline + 1);
                                {
                                    std::lock_guard lock(mutex_);
                                    messages_.push_back(request);
                                }
                                for (const auto& message : reply_(request))
                                {
                                    const auto bytes = message.dump() + "\n";
                                    // 主动拆分反馈，检查 UTF-8 NDJSON 的粘包与半包处理。
                                    for (std::size_t offset = 0; offset < bytes.size();)
                                    {
                                        const int chunk = static_cast<int>(
                                            std::min<std::size_t>(7, bytes.size() - offset)
                                        );
                                        const auto written =
                                            send(client, bytes.data() + offset, chunk, 0);
                                        if (written <= 0)
                                        {
                                            throw std::runtime_error("Test peer send failed");
                                        }
                                        offset += written;
                                    }
                                }
                            }
                        }
                    }
                    catch (...)
                    {
                    }
                    if (client != INVALID_SOCKET)
                    {
                        shutdown(client, SD_BOTH);
                        closesocket(client);
                    }
                }
            );
        }

        ~TcpPeer()
        {
            worker_.request_stop();
            if (worker_.joinable())
            {
                worker_.join();
            }
            closesocket(listener_);
        }

        std::vector<Json> Messages()
        {
            std::lock_guard lock(mutex_);
            return messages_;
        }

        int port = 0;

      private:
        SOCKET listener_ = INVALID_SOCKET;
        std::jthread worker_;
        std::function<std::vector<Json>(const Json&)> reply_;
        std::vector<Json> messages_;
        std::mutex mutex_;
    };

    Json Feedback(const Json& request, const char* state)
    {
        return {
            {"type", "robot_feedback"},
            {"version", 2},
            {"runId", request.at("runId")},
            {"sequence", request.at("sequence")},
            {"itemId", request.at("itemId")},
            {"status", state}
        };
    }

    struct ChildProcess
    {
        PROCESS_INFORMATION process = {};

        ChildProcess(const fs::path& executable, const std::wstring& pipe)
        {
            auto command = L"\"" + executable.wstring() + L"\" --execution-host " + pipe;
            STARTUPINFOW startup = {};
            startup.cb = sizeof(startup);
            startup.dwFlags = STARTF_USESHOWWINDOW;
            startup.wShowWindow = SW_HIDE;
            if (!CreateProcessW(
                    executable.c_str(),
                    command.data(),
                    nullptr,
                    nullptr,
                    FALSE,
                    CREATE_NO_WINDOW,
                    nullptr,
                    executable.parent_path().c_str(),
                    &startup,
                    &process
                ))
            {
                throw std::runtime_error("Unable to start isolated twin execution host");
            }
        }

        ~ChildProcess()
        {
            if (WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT)
            {
                TerminateProcess(process.hProcess, 0);
                WaitForSingleObject(process.hProcess, 3000);
            }
            CloseHandle(process.hThread);
            CloseHandle(process.hProcess);
        }
    };
}

DigitalTwin::Json VerifyParity(const DigitalTwin::fs::path& directory)
{
    using namespace DigitalTwin;
    Json checks = Json::array();
    const auto check = [&](bool condition, const std::string& name)
    {
        if (!condition)
        {
            throw std::runtime_error("WPF parity failed: " + name);
        }
        checks.push_back(name);
    };
    const auto reject = [&](auto action, const std::string& name)
    {
        bool failed = false;
        try
        {
            action();
        }
        catch (const std::exception&)
        {
            failed = true;
        }
        check(failed, name);
    };
    fs::create_directories(directory);
    const auto root = ExecutableDirectory().parent_path().parent_path().parent_path();
    const auto fixtures = root / L"tests/YoloFixtures";
    const auto model = [&](const std::wstring& name, int task = 0)
    {
        auto settings = DefaultYoloModel();
        settings["ModelPath"] = Utf8((fixtures / (name + L".onnx")).wstring());
        settings["LabelsPath"] = Utf8((fixtures / L"labels.txt").wstring());
        settings["InputSize"] = 32;
        settings["Task"] = task;
        return settings;
    };
    check(
        Sha256("abc") == "BA7816BF8F01CFEA414140DE5DAE2223B00361A396177A9CB410FF61F20015AD",
        "standard SHA-256 vector"
    );
    cv::Mat image(32, 64, CV_8UC3, cv::Scalar::all(255));
    cv::rectangle(image, {20, 8, 24, 16}, cv::Scalar::all(0), -1);
    const auto source = image.clone();
    {
        YoloSession session(model(L"grid"));
        const auto first = session.Predict(image);
        const auto second = session.Predict(image);
        check(
            first.report.at("Task") == "detect" && first.report.at("Detections").size() == 2,
            "actual ONNX grid and class-aware NMS"
        );
        check(second.report == first.report, "native model session reuse");
        check(
            first.image.size() == image.size() && cv::norm(image, source, cv::NORM_INF) == 0,
            "YOLO preserves source and dimensions"
        );
        bool geometry = false;
        for (const auto& detection : first.report.at("Detections"))
        {
            if (detection.at("ClassId") == 0)
            {
                geometry = detection.at("X") == 16 && detection.at("Y") == 16
                           && detection.at("Width") == 32 && detection.at("Height") == 16;
                check(detection.at("Name") == Json("产品\"A\\B"), "UTF-8 and escaped model labels");
            }
        }
        check(geometry, "letterbox coordinates restore and clip to source");
        check(
            session.Metadata().at("ModelSha256") == Json(Sha256(ReadText(fixtures / L"grid.onnx"))),
            "actual model fingerprint"
        );
    }
    for (const auto& [name, task] : std::vector<std::pair<std::wstring, int>>{
             {L"pose", 3}, {L"obb", 4}, {L"segment", 2}, {L"classify", 5}, {L"semantic", 6}
         })
    {
        YoloSession session(model(name, task));
        const auto result = session.Predict(image);
        check(
            result.report.at("Task") == Json(Utf8(name)) && !result.image.empty(),
            "native task output " + Utf8(name)
        );
        if (task == 3)
        {
            check(
                result.report.at("Detections").front().at("Keypoints").size() == 1,
                "pose keypoint evidence"
            );
        }
    }
    for (const int channels : {1, 4})
    {
        cv::Mat pixels(32, 32, channels == 1 ? CV_8UC1 : CV_8UC4, cv::Scalar::all(0));
        YoloSession session(model(L"end2end"));
        const auto result = session.Predict(pixels);
        check(
            result.image.channels() == 3 && result.report.at("Detections").size() == 2,
            "YOLO Gray/BGRA input " + std::to_string(channels)
        );
    }
    {
        auto settings = model(L"grid");
        settings["Confidence"] = .95;
        YoloSession session(settings);
        check(
            session.Predict(image).report.at("Detections").empty(),
            "YOLO empty result at high threshold"
        );
    }
    reject(
        [&]
        {
            YoloSession session(model(L"invalid", 1));
            session.Predict(image);
        },
        "malformed YOLO tensor rejected"
    );
    reject(
        [&]
        {
            YoloSession session(model(L"invalid-segment", 2));
            session.Predict(image);
        },
        "malformed mask tensor rejected"
    );
    {
        auto settings = DefaultYoloModel();
        YoloSession session(settings);
        const auto bus = ReadImage(root / L"docs/yolo/bus.jpg");
        const auto result = session.Predict(bus);
        bool foundBus = false;
        bool foundPerson = false;
        for (const auto& detection : result.report.at("Detections"))
        {
            foundBus = foundBus || detection.at("Name") == "bus";
            foundPerson = foundPerson || detection.at("Name") == "person";
        }
        check(foundBus && foundPerson, "bundled real YOLO26n detects bus and people");
        WriteImage(directory / L"yolo-bus.png", result.image);
        AtomicWrite(directory / L"yolo-bus.json", result.report.dump(2));
    }
    Settings recipe;
    recipe.filter = 4;
    recipe.min_area = 10;
    const auto measurement = Measure(image, recipe);
    const auto product = SaveProduct(directory, "Parity product", image, measurement, recipe);
    ArrivalGate gate(2);
    check(
        !gate.Observe(false, product.id) && gate.ItemId().empty(),
        "startup requires stable empty station"
    );
    gate.Observe(true, "");
    gate.Observe(true, "");
    check(
        !gate.Observe(false, product.id, 1) && !gate.Observe(false, product.id, 2),
        "stable frames reset on track change"
    );
    check(gate.Observe(false, product.id, 2), "stable unique target triggers once");
    const auto firstId = gate.ItemId();
    check(
        !gate.Observe(false, product.id, 3) && gate.ItemId() == firstId,
        "resident object never resends after track flicker"
    );
    gate.Observe(true, "");
    check(!gate.Observe(false, product.id), "one empty frame cannot unlock next item");
    gate.Observe(true, "");
    gate.Observe(true, "");
    gate.Observe(false, product.id);
    check(
        gate.Observe(false, product.id) && gate.ItemId() != firstId,
        "stable departure allocates next item identity"
    );

    Preferences options;
    options.useTwinSimulation = false;
    options.host = "127.0.0.1";
    options.port = 5000;
    options.stableFrames = 2;
    options.samplingHz = 20;
    options.engine = "Yolo";
    options.yolo["Model"] = model(L"pose", 3);
    options.yolo["Mappings"] = Json::array({{{"ClassId", 0}, {"ProductId", product.id}}});
    ValidateYoloAutomation(options, {product});
    const auto detection = [](int classId = 0, int x = 18, int width = 28)
    {
        return Json{
            {"ClassId", classId},
            {"Name", "产品"},
            {"Confidence", .9},
            {"X", x},
            {"Y", 6},
            {"Width", width},
            {"Height", 20},
            {"Angle", 0},
            {"Keypoints", Json::array()}
        };
    };
    const auto infer = [&](DetectionTracker& tracker,
                           const Json& detections,
                           const Preferences& settings,
                           const std::vector<Product>& products)
    {
        return EvaluateYolo(
            image,
            {image, {{"Task", "detect"}, {"Detections", detections}}},
            settings,
            products,
            tracker
        );
    };
    DetectionTracker tracker(.3, 2);
    check(infer(tracker, Json::array(), options, {product}).isEmpty, "YOLO starts empty");
    const auto matched = infer(tracker, Json::array({detection()}), options, {product});
    check(
        matched.status == RecognitionStatus::Recognized && matched.product->id == product.id
            && !matched.hasGeometry,
        "YOLO product mapping never invents geometric measurements"
    );
    const auto trackId = matched.yoloEvidence.at("SelectedTrackId");
    const auto moved = infer(tracker, Json::array({detection(0, 19)}), options, {product});
    check(moved.yoloEvidence.at("SelectedTrackId") == trackId, "IoU associates moving target");
    const auto flicker = infer(tracker, Json::array({detection(1, 19)}), options, {product});
    check(
        flicker.status == RecognitionStatus::NoMatch && !flicker.isEmpty
            && flicker.yoloEvidence.at("SelectedTrackId") == trackId,
        "unmapped class retains occupancy and physical track"
    );
    check(
        !infer(tracker, Json::array(), options, {product}).isEmpty,
        "first missed detection stays occupied"
    );
    check(
        !infer(tracker, Json::array(), options, {product}).isEmpty,
        "second missed detection stays occupied"
    );
    check(
        infer(tracker, Json::array(), options, {product}).isEmpty,
        "expired tracks permit empty station"
    );
    auto roi = options;
    roi.yolo["RoiWidth"] = .5;
    DetectionTracker roiTracker(.3, 2);
    check(
        infer(roiTracker, Json::array({detection(0, 40, 10)}), roi, {product}).isEmpty,
        "ROI-external target ignored"
    );
    const auto border = infer(roiTracker, Json::array({detection(0, 25, 20)}), roi, {product});
    check(
        !border.isEmpty && border.status == RecognitionStatus::InvalidTarget,
        "ROI boundary target occupies station without sending"
    );
    auto joint = options;
    joint.engine = "YoloWithContour";
    DetectionTracker jointTracker(.3, 0);
    const auto checked = infer(jointTracker, Json::array({detection()}), joint, {product});
    check(
        checked.status == RecognitionStatus::Recognized && checked.hasGeometry
            && checked.area == product.area,
        "joint mode reuses full-frame contour recipe"
    );
    auto wrongProduct = product;
    wrongProduct.area *= 2;
    check(
        infer(jointTracker, Json::array({detection()}), joint, {wrongProduct}).status
            == RecognitionStatus::NoMatch,
        "joint mode rejects matching class with wrong geometry"
    );
    const auto pureMessage = Json::parse(RobotMessage(NewId(), 1, matched));
    check(
        pureMessage.at("areaPx2").is_null() && pureMessage.at("perimeterPx").is_null()
            && pureMessage.at("recognitionMethod") == "Yolo",
        "YOLO protocol nullable geometry and engine evidence"
    );

    RobotClient robot;
    TcpPeer peer(
        [](const Json& request)
        {
            return std::vector<Json>{
                Feedback(request, "accepted"),
                Feedback(request, "executing"),
                Feedback(request, "completed")
            };
        }
    );
    options.port = peer.port;
    options.engine = "Contour";
    options.requireRobotFeedback = true;
    robot.Connect(options);
    auto input = ImageSequenceInput(root / L"samples/twin-link-demo/frames");
    const auto demo = LoadProduct(root / L"samples/twin-link-demo/product");
    options.stableFrames = 3;
    const auto workflowDir = directory / L"workflow";
    std::vector<AutomaticSample> samples;
    RunSorting(
        std::move(input),
        {demo},
        options,
        robot,
        workflowDir / L"run.jsonl",
        [&](AutomaticSample sample, cv::Mat)
        {
            samples.push_back(std::move(sample));
        },
        {}
    );
    check(samples.size() == 21, "finite image playback keeps every frame");
    std::vector<AutomaticSample> submitted;
    for (const auto& sample : samples)
    {
        if (sample.sent)
        {
            submitted.push_back(sample);
        }
    }
    check(
        submitted.size() == 2 && submitted[0].itemId != submitted[1].itemId,
        "two resident workpieces each submitted once"
    );
    check(
        submitted[0].workflowState == "机器人已完成"
            && submitted[1].workflowState == "机器人已完成",
        "fragmented TCP v2 accepted-executing-completed chain"
    );
    const auto history = QueryHistory(workflowDir, {});
    check(
        history.summary.at("Items") == 2 && history.summary.at("Completed") == 2,
        "history counts pieces rather than samples"
    );
    check(
        history.summary.at("SimulationCompleted") == 0,
        "physical TCP domain separated from simulation"
    );
    check(
        !EvidencePath(
             history.items.front(), history.items.front().at("OriginalImage").get<std::string>()
        )
             .empty(),
        "original image evidence persisted before submission"
    );
    check(
        ReadHistoryContext(history.items.front()).find("OpenCvVersion") != std::string::npos,
        "parameter context fingerprint verified"
    );
    check(
        EvidencePath(history.items.front(), "../outside.png").empty(), "evidence traversal rejected"
    );
    HistoryQuery filter;
    filter.product = "does-not-exist";
    check(QueryHistory(workflowDir, filter).items.empty(), "history product filter");
    filter = {};
    filter.outcome = "Failed";
    check(QueryHistory(workflowDir, filter).items.empty(), "history outcome filter");
    ExportHistoryCsv(directory / L"history.csv", history.items);
    ExportEvidenceZip(directory / L"evidence.zip", history.items.front());
    check(
        ReadText(directory / L"history.csv").find("TwinSimulation") == std::string::npos,
        "history CSV retains execution domain"
    );
    const auto zip = ReadText(directory / L"evidence.zip", 64 * 1024 * 1024);
    check(
        zip.starts_with("PK") && zip.find("context.json") != std::string::npos
            && zip.find("item.json") != std::string::npos,
        "ZIP package contains item and version context"
    );
    auto malicious = history.items;
    malicious.front()["Product"] = "=2+2";
    ExportHistoryCsv(directory / L"escaped.csv", malicious);
    check(
        ReadText(directory / L"escaped.csv").find("'=2+2") != std::string::npos,
        "history CSV neutralizes formula-like text"
    );
    const auto contextPath = EvidencePath(history.items.front(), "context.json");
    const auto context = ReadText(contextPath);
    AtomicWrite(contextPath, context + " ");
    reject(
        [&]
        {
            ReadHistoryContext(history.items.front());
        },
        "modified context fingerprint rejected"
    );
    AtomicWrite(contextPath, context);
    robot.Disconnect();

    // 使用真实 ONNX 推理、显式仿真空场和 TCP 反馈验证两种自动引擎的完整链路。
    for (const auto& engine : {std::string("Yolo"), std::string("YoloWithContour")})
    {
        TcpPeer enginePeer(
            [](const Json& request)
            {
                return std::vector<Json>{
                    Feedback(request, "accepted"),
                    Feedback(request, "executing"),
                    Feedback(request, "completed")
                };
            }
        );
        auto settings = options;
        settings.port = enginePeer.port;
        settings.engine = engine;
        settings.stableFrames = 2;
        settings.yolo["InferenceHz"] = 20;
        YoloSession version(settings.yolo.at("Model"));
        settings.yolo["ExpectedModelSha256"] = version.Metadata().at("ModelSha256");
        settings.yolo["ExpectedLabelsSha256"] = version.Metadata().at("LabelsSha256");
        auto automaticInput = ProductSampleInput({product}, settings.stableFrames);
        const auto capture = automaticInput.capture;
        int frame = 0;
        automaticInput.capture = [capture, &frame]
        {
            if (frame++ == 14)
            {
                throw FrameSequenceEnded();
            }
            return capture();
        };
        robot.Connect(settings);
        const auto runDirectory = directory / Wide(engine);
        RunSorting(
            std::move(automaticInput),
            {product},
            settings,
            robot,
            runDirectory / L"run.jsonl",
            [](AutomaticSample, cv::Mat)
            {
            },
            {}
        );
        const auto result = QueryHistory(runDirectory, {});
        check(
            result.summary.at("Completed") == 2 && result.items.front().at("Method") == engine,
            "full native ONNX automatic workflow " + engine
        );
        check(
            (engine == "Yolo") == result.items.front().at("Area").is_null(),
            "automatic history geometry semantics " + engine
        );
        settings.yolo["ExpectedModelSha256"] = "changed";
        reject(
            [&]
            {
                RunSorting(
                    ProductSampleInput({product}, 2),
                    {product},
                    settings,
                    robot,
                    runDirectory / L"rejected.jsonl",
                    [](AutomaticSample, cv::Mat)
                    {
                    },
                    {}
                );
            },
            "changed model fingerprint blocks automatic startup " + engine
        );
        robot.Disconnect();
    }
    auto duplicateMappings = options;
    duplicateMappings.yolo["Mappings"].push_back(duplicateMappings.yolo["Mappings"].front());
    reject(
        [&]
        {
            ValidateYoloAutomation(duplicateMappings, {product});
        },
        "duplicate class mapping rejected"
    );

    const auto retained = directory / L"retention";
    const auto staleImages = retained / L"old.jsonl.trace/images";
    AtomicWrite(staleImages / L"expired.png", "expired");
    AtomicWrite(staleImages / L"keep.json", "business record");
    AtomicWrite(retained / L"old.jsonl.trace/context.json", "context");
    fs::last_write_time(
        staleImages / L"expired.png", fs::file_time_type::clock::now() - std::chrono::hours(24 * 40)
    );
    const auto retentionLog = retained / L"new.jsonl";
    AtomicWrite(retentionLog, "");
    {
        RunTrace trace(retentionLog, NewId(), {product}, options);
        trace.Observe(NewId(), 1, image, matched, true);
    }
    check(
        !fs::exists(staleImages / L"expired.png") && fs::exists(staleImages / L"keep.json")
            && fs::exists(retained / L"old.jsonl.trace/context.json"),
        "retention removes only expired evidence PNGs"
    );
    AtomicWrite(
        retained / L"history-settings.json",
        Json({{"SaveImages", false}, {"RetentionDays", 30}, {"ImageLimitMb", 1}}).dump()
    );
    const auto noImagesLog = retained / L"disabled.jsonl";
    AtomicWrite(noImagesLog, "");
    {
        RunTrace trace(noImagesLog, NewId(), {product}, options);
        trace.Observe(NewId(), 1, image, matched, true);
        trace.State("completed", "Completed", true);
    }
    check(
        QueryHistory(retained, {}).summary.at("Items") == 2
            && !fs::exists(retained / L"disabled.jsonl.trace/images"),
        "disabled image retention keeps business history"
    );
    {
        TelemetryPublisher telemetry(L"DigitalTwin.Unavailable." + Wide(NewId()));
        telemetry.SetSession(true, {product});
        const auto started = std::chrono::steady_clock::now();
        for (int index = 0; index < 1000; ++index)
        {
            telemetry.Publish(samples.front());
        }
        check(
            std::chrono::steady_clock::now() - started < 1s,
            "unavailable telemetry consumer never blocks execution publishing"
        );
        telemetry.SetEnabled(false);
    }

    for (const auto& mode :
         {std::string("out-of-order"), std::string("timeout"), std::string("busy")})
    {
        TcpPeer bad(
            [mode](const Json& request)
            {
                if (mode == "timeout")
                {
                    return std::vector<Json>();
                }
                return std::vector<Json>{Feedback(request, mode == "busy" ? "busy" : "completed")};
            }
        );
        options.port = bad.port;
        options.feedbackTimeout = 1;
        robot.Connect(options);
        const auto decision = Recognize(image, {product}, 5, 5);
        const auto id = NewId();
        const auto run = NewId();
        robot.Submit(run, 1, decision, options, id);
        reject(
            [&]
            {
                robot.WaitForCompletion(run, 1, id, options);
            },
            "robot feedback rejects " + mode
        );
        robot.Disconnect();
    }

    const auto legacyDir = directory / L"legacy";
    AtomicWrite(legacyDir / L"old.jsonl", samples.front().ToJson().dump() + "\n{broken\n");
    const auto old = QueryHistory(legacyDir, {});
    check(
        old.summary.at("Items") == 0 && old.summary.at("LegacySamples") == 1
            && !old.warnings.empty(),
        "old unnumbered logs are samples and malformed tails produce warnings"
    );
    std::stop_source cancelled;
    cancelled.request_stop();
    reject(
        [&]
        {
            QueryHistory(workflowDir, {}, cancelled.get_token());
        },
        "history query cancellation"
    );

    const fs::path host =
        L"D:\\WorkSpace\\Codex\\RobotVisionSortingTwin\\tests\\bin\\Release\\net10.0-windows\\RobotVisionSortingTwin.Verify.exe";
    if (fs::is_regular_file(host))
    {
        const auto pipe = L"DigitalTwin.NativeParity." + Wide(NewId());
        ChildProcess process(host, pipe);
        RobotClient twin;
        twin.SetPipeName(pipe);
        auto settings = options;
        settings.useTwinSimulation = true;
        settings.requireRobotFeedback = false;
        settings.feedbackTimeout = 5;
        settings.completionTimeout = 30;
        settings.port = 0;
        settings.host.clear();
        settings.useImageSequence = true;
        twin.Connect(settings);
        twin.Prepare({demo}, settings);
        std::vector<AutomaticSample> twinSamples;
        const auto twinDir = directory / L"actual-twin";
        RunSorting(
            ImageSequenceInput(root / L"samples/twin-link-demo/frames"),
            {demo},
            settings,
            twin,
            twinDir / L"run.jsonl",
            [&](AutomaticSample sample, cv::Mat)
            {
                twinSamples.push_back(std::move(sample));
            },
            {}
        );
        std::vector<AutomaticSample> sent;
        for (const auto& sample : twinSamples)
        {
            if (sample.sent)
            {
                sent.push_back(sample);
            }
        }
        check(
            twinSamples.size() == 21 && sent.size() == 2,
            "actual independent twin process receives exactly two workpieces"
        );
        check(
            sent.front().workflowState == "沙盘仿真已完成"
                && sent.front().executionDomain == "TwinSimulation",
            "simulation completion is mandatory and explicitly labelled"
        );
        std::this_thread::sleep_for(1200ms);
        check(
            twin.RemoteState().at("sorted") == 2 && twin.RemoteState().value("paused", false),
            "finite replay pauses actual twin after sorting"
        );
        check(
            twin.RemoteState().value("previewAvailable", false),
            "annotated JPEG reaches actual twin vision window"
        );
        const auto first = sent.front();
        settings.requireRobotFeedback = true;
        twin.Submit(first.runId, first.sequence, first.decision, settings, first.itemId);
        twin.WaitForCompletion(first.runId, first.sequence, first.itemId, settings);
        std::this_thread::sleep_for(4200ms);
        check(
            twin.IsConnected() && twin.RemoteState().at("sorted") == 2,
            "idle heartbeat and duplicate-command protection in actual twin"
        );
        const auto twinHistory = QueryHistory(twinDir, {});
        check(
            twinHistory.summary.at("Completed") == 2
                && twinHistory.summary.at("SimulationCompleted") == 2,
            "history explicitly separates simulation completion"
        );
        std::stop_source stop;
        reject(
            [&]
            {
                RunSorting(
                    ImageSequenceInput(root / L"samples/twin-link-demo/frames"),
                    {demo},
                    settings,
                    twin,
                    twinDir / L"cancelled.jsonl",
                    [](AutomaticSample, cv::Mat)
                    {
                    },
                    stop.get_token(),
                    [&](std::string state)
                    {
                        if (state == "沙盘仿真执行中")
                        {
                            stop.request_stop();
                        }
                    }
                );
            },
            "cancel during actual twin execution interrupts feedback wait"
        );
        check(
            !twin.IsConnected() && QueryHistory(twinDir, {}).summary.at("Unknown") == 1,
            "cancelled item remains unknown and disconnects instead of inventing completion"
        );
    }
    else
    {
        checks.push_back("SKIPPED optional external twin host: not installed");
    }
    AtomicWrite(
        directory / L"parity-report.json", Json({{"passed", true}, {"checks", checks}}).dump(2)
    );
    return checks;
}
