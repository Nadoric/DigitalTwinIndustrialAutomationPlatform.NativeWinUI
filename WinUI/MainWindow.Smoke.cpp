#include "MainWindow.h"

#include <robuffer.h>
#include <opencv2/imgproc.hpp>
#include <chrono>

namespace DigitalTwin::UI
{
    namespace
    {
        winrt::Windows::Foundation::IAsyncAction Pause(int milliseconds)
        {
            co_await winrt::resume_after(std::chrono::milliseconds(milliseconds));
        }

        winrt::Windows::Foundation::IAsyncAction WaitUntil(std::function<bool()> ready)
        {
            for (int attempt = 0; attempt < 600; ++attempt)
            {
                if (ready())
                {
                    co_return;
                }
                co_await Pause(50);
            }
            throw std::runtime_error("UI operation timed out");
        }

        winrt::Windows::Foundation::IAsyncAction Screenshot(FrameworkElement element, fs::path path)
        {
            RenderTargetBitmap bitmap;
            co_await bitmap.RenderAsync(element);
            const auto buffer = co_await bitmap.GetPixelsAsync();
            auto access = buffer.as<::Windows::Storage::Streams::IBufferByteAccess>();
            byte* pixels = nullptr;
            winrt::check_hresult(access->Buffer(&pixels));
            const cv::Mat image(bitmap.PixelHeight(), bitmap.PixelWidth(), CV_8UC4, pixels);
            // WinUI 提供预乘像素，PNG 需要直通透明度，玻璃区域才不会在预览中变暗。
            cv::Mat straightAlpha;
            cv::cvtColor(image, straightAlpha, cv::COLOR_mRGBA2RGBA);
            WriteImage(path, straightAlpha);
        }
    }

    winrt::fire_and_forget MainWindow::Smoke()
    {
        const auto lifetime = shared_from_this();
        Json report = {
            {"language", "C++20"},
            {"opencv", CV_VERSION},
            {"passed", false},
            {"checks", Json::array()}
        };
        const auto check = [&](bool condition, const std::string& name)
        {
            if (!condition)
            {
                throw std::runtime_error("UI smoke failed: " + name);
            }
            report["checks"].push_back(name);
        };
        try
        {
            fs::create_directories(verificationDirectory_);
            check(
                GetModuleHandleW(L"coreclr.dll") == nullptr
                    && GetModuleHandleW(L"clr.dll") == nullptr
                    && GetModuleHandleW(L"mscoree.dll") == nullptr,
                "no .NET runtime loaded"
            );
            co_await Pause(500);
            check(
                root_.ActualWidth() > 0 && root_.ActualHeight() > 0, "native WinUI window loaded"
            );
            co_await Screenshot(root_, verificationDirectory_ / L"winui-home-cpp.png");
            NavigateFeature(L"workspace");
            cv::Mat image(480, 640, CV_8UC3, cv::Scalar::all(245));
            cv::rectangle(image, cv::Rect(180, 120, 210, 180), cv::Scalar(25, 35, 45), -1);
            cv::circle(image, cv::Point(245, 180), 22, cv::Scalar(90, 85, 80), -1);
            const auto input = verificationDirectory_ / L"WinUI输入样本.png";
            WriteImage(input, image);
            ImportPaths({input});
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(!source_.empty(), "Unicode image import");
            template_ = source_(cv::Rect(170, 110, 110, 100)).clone();
            for (const auto operation :
                 {Operation::Original,
                  Operation::Grayscale,
                  Operation::Filter,
                  Operation::Edges,
                  Operation::Contours,
                  Operation::Detect,
                  Operation::Morphology,
                  Operation::Match,
                  Operation::Histogram})
            {
                ProcessImage(operation);
                co_await WaitUntil(
                    [this]
                    {
                        return !busy_;
                    }
                );
                check(
                    operation_ == operation && !display_.empty(),
                    "OpenCV image tool " + std::to_string(static_cast<int>(operation))
                );
            }
            check(manualRecords_.size() == 1, "manual detection record");
            SetFit(false);
            check(previewImage_.Width() == display_.cols, "native pixel sizing");
            SetFit(true);
            workspaceTabs_.SelectedItem(workspaceTabs_.TabItems().GetAt(1));
            co_await WaitUntil(
                [this]
                {
                    return search_.IsLoaded();
                }
            );
            co_await Pause(150);
            search_.Text(L"does-not-exist");
            co_await WaitUntil(
                [this]
                {
                    return visibleFiles_.empty();
                }
            );
            check(visibleFiles_.empty(), "file filter excludes unmatched path");
            search_.Text(L"输入样本");
            co_await WaitUntil(
                [this]
                {
                    return visibleFiles_.size() == 1;
                }
            );
            check(visibleFiles_.size() == 1, "Unicode file filter");
            search_.Text(L"");
            NavigateFeature(L"settings");
            recipeNumbers_.at("Threshold").Value(145);
            recipeNumbers_.at("GaussianSigma").Value(1.2);
            ApplyRecipe();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(
                preferences_.recipe.threshold == 145 && preferences_.recipe.gaussian_sigma == 1.2,
                "recipe controls apply and roundtrip"
            );
            co_await Pause(200);
            co_await Screenshot(root_, verificationDirectory_ / L"winui-settings-cpp.png");
            NavigateFeature(L"workspace");
            workspaceTabs_.SelectedItem(workspaceTabs_.TabItems().GetAt(0));
            co_await Pause(150);
            MeasureImage();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(measurement_ && measurement_->IsSingleTarget(), "single target measurement");
            productName_.Text(L"C++ 验证产品");
            productDirectory_.Text((verificationDirectory_ / L"products").wstring());
            SaveProductClass();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(products_.size() == 1, "native product enrollment and index");
            const auto loaded = LoadProduct(products_.front().directory);
            check(loaded.name == Utf8(L"C++ 验证产品"), "existing product JSON schema");
            productsView_.SelectedIndex(0);
            UseProduct();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(source_.size() == image.size(), "product sample reload");
            const auto decision = Recognize(source_, products_, 5, 5);
            check(decision.status == RecognitionStatus::Recognized, "unique product recognition");
            ProcessImage(Operation::Contours);
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            co_await Pause(200);
            co_await Screenshot(root_, verificationDirectory_ / L"winui-workspace-cpp.png");
            NavigateFeature(L"help");
            check(pages_.at(L"help").Visibility() == Visibility::Visible, "help navigation");

            NavigateFeature(L"yolo");
            co_await Pause(200);
            check(
                pages_.at(L"yolo").Visibility() == Visibility::Visible,
                "glass YOLO settings and results page"
            );
            auto model = DefaultYoloModel();
            const auto fixtureRoot = ExecutableDirectory().parent_path().parent_path().parent_path()
                                     / L"tests/YoloFixtures";
            if (fs::exists(fixtureRoot / L"pose.onnx"))
            {
                model["ModelPath"] = Utf8((fixtureRoot / L"pose.onnx").wstring());
                model["LabelsPath"] = Utf8((fixtureRoot / L"labels.txt").wstring());
                model["InputSize"] = 32;
                model["Task"] = 3;
            }
            syncingFeatures_ = true;
            LoadModelFields("manual", model);
            syncingFeatures_ = false;
            ApplyYolo();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(
                manualYolo_.at("ModelPath") == model.at("ModelPath"),
                "manual YOLO settings persist independently"
            );
            RunYolo();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(
                !lastYoloReport_.is_null() && lastYoloReport_.contains("Detections"),
                "real C++ YOLO UI inference and structured result"
            );
            co_await Screenshot(root_, verificationDirectory_ / L"winui-yolo-cpp.png");
            NavigateFeature(L"automation");
            syncingFeatures_ = true;
            automaticYoloDraft_["Model"] = model;
            automaticYoloDraft_["Mappings"] =
                Json::array({{{"ClassId", 0}, {"ProductId", products_.front().id}}});
            LoadModelFields("automatic", model);
            featureChoices_.at("Engine").SelectedIndex(2);
            syncingFeatures_ = false;
            RefreshMappings();
            co_await Pause(100);
            ApplyAutomation();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(
                preferences_.engine == "YoloWithContour"
                    && preferences_.yolo.at("Mappings").size() == 1,
                "automatic engine mapping controls roundtrip"
            );
            check(
                preferences_.yolo.at("ExpectedModelSha256").get<std::string>().size() == 64,
                "automatic model fingerprint saved"
            );
            check(
                preferences_.useTwinSimulation && preferences_.port == 0,
                "default twin input needs no TCP port or camera"
            );
            co_await Pause(100);
            co_await Screenshot(root_, verificationDirectory_ / L"winui-automation-cpp.png");
            const auto historyLog = dataDirectory_ / L"run-logs" / (Wide(NewId()) + L".jsonl");
            AtomicWrite(historyLog, "");
            {
                // 验证数据位于隔离目录；此处构造追溯样本，不代表任何真实执行结果。
                auto options = preferences_;
                options.engine = "Contour";
                RunTrace trace(historyLog, NewId(), products_, options);
                const auto traceDecision = Recognize(source_, products_, 5, 5);
                trace.Observe(NewId(), 1, source_, traceDecision, true);
                trace.State("沙盘仿真已完成", "Completed", true, 15);
            }
            NavigateFeature(L"history");
            historyDirectory_ = dataDirectory_ / L"run-logs";
            QueryRunHistory();
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(!historyResult_.items.empty(), "history page reads item snapshots");
            historyView_.SelectedIndex(0);
            co_await Pause(50);
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(
                historyOriginal_.Source() && historyAnnotated_.Source(),
                "history page renders original and annotated evidence"
            );
            check(!historyDetails_.Text().empty(), "history detail and verified parameter context");
            ExportHistoryCsv(verificationDirectory_ / L"ui-history.csv", historyResult_.items);
            ExportEvidenceZip(
                verificationDirectory_ / L"ui-evidence.zip", historyResult_.items.front()
            );
            check(
                fs::file_size(verificationDirectory_ / L"ui-evidence.zip") > 0,
                "history CSV and ZIP export"
            );
            co_await Pause(100);
            co_await Screenshot(root_, verificationDirectory_ / L"winui-history-cpp.png");
            NavigateFeature(L"workspace");
            ProcessImage(Operation::Original);
            co_await WaitUntil(
                [this]
                {
                    return !busy_;
                }
            );
            check(lastYoloReport_.is_null(), "replacing image invalidates old YOLO export");
            report["passed"] = true;
        }
        catch (const winrt::hresult_error& error)
        {
            report["error"] = winrt::to_string(error.message());
        }
        catch (const std::exception& error)
        {
            report["error"] = error.what();
        }
        try
        {
            AtomicWrite(verificationDirectory_ / L"winui-smoke-report-cpp.json", report.dump(2));
        }
        catch (...)
        {
            OutputDebugStringW(L"Unable to write WinUI smoke report");
        }
        CloseAsync();
    }
}
