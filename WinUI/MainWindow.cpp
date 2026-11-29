#include "MainWindow.h"

#include <microsoft.ui.xaml.window.h>
#include <robuffer.h>
#include <winrt/Microsoft.UI.Input.h>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

namespace DigitalTwin::UI
{
    MainWindow::MainWindow(bool smoke, fs::path verificationDirectory)
        : smoke_(smoke), verificationDirectory_(std::move(verificationDirectory))
    {
        dataDirectory_ = smoke_ ? verificationDirectory_ / L"isolated-data" : ApplicationData();
        historyDirectory_ = dataDirectory_ / L"run-logs";
        if (!smoke_)
        {
            try
            {
                preferences_ = Preferences::Load(dataDirectory_);
                if (fs::is_regular_file(dataDirectory_ / L"yolo.json"))
                {
                    const auto model = Json::parse(ReadText(dataDirectory_ / L"yolo.json"));
                    ValidateYoloModel(model, false);
                    manualYolo_ = model;
                }
            }
            catch (const std::exception& error)
            {
                status_.Text(L"配置加载失败，已使用默认值：" + Wide(error.what()));
            }
        }
    }

    MainWindow::~MainWindow()
    {
        deviceThread_.request_stop();
        actionThread_.request_stop();
        actionCancellation_.request_stop();
        if (actionThread_.joinable())
        {
            actionThread_.join();
        }
        robot_.Disconnect();
        if (deviceThread_.joinable())
        {
            deviceThread_.join();
        }
    }

    HWND MainWindow::Handle() const
    {
        return NativeHandle(window_);
    }

    HWND MainWindow::NativeHandle(const Window& window)
    {
        HWND handle = nullptr;
        winrt::check_hresult(window.as<IWindowNative>()->get_WindowHandle(&handle));
        return handle;
    }

    void MainWindow::SetWindowIcon(const Window& window)
    {
        wchar_t executable[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, executable, MAX_PATH);
        const auto icon = fs::path(executable).parent_path() / L"Assets" / L"PlatformIcon.ico";
        if (fs::exists(icon))
        {
            window.AppWindow().SetIcon(icon.wstring());
        }
    }

    void MainWindow::Initialize()
    {
        window_ = Window();
        // 系统桌面亚克力负责窗口背后的磨砂效果，卡片再叠加应用内玻璃层。
        window_.SystemBackdrop(DesktopAcrylicBackdrop());
        dispatcher_ = window_.DispatcherQueue();
        window_.Title(L"数字孪生工业自动化平台");
        StyleTitleBar(window_);
        window_.AppWindow().Resize({1560, 980});
        SetWindowIcon(window_);
        BuildLayout();
        window_.Content(root_);
        LoadRecipeFields();
        SyncThreshold();
        host_.Text(Wide(preferences_.host));
        port_.Value(preferences_.port);
        areaTolerance_.Value(preferences_.areaTolerance);
        perimeterTolerance_.Value(preferences_.perimeterTolerance);
        samplingHz_.Value(preferences_.samplingHz);
        connectTimeout_.Value(preferences_.connectTimeout);
        sendTimeout_.Value(preferences_.sendTimeout);
        productDirectory_.Text(preferences_.productDirectory.wstring());
        LoadFeatureSettings();
        if (!smoke_)
        {
            telemetry_ = std::make_unique<TelemetryPublisher>();
            telemetry_->SetEnabled(preferences_.telemetryEnabled);
            telemetry_->SetSession(false, products_);
        }
        RegisterShortcuts();

        thresholdTimer_ = DispatcherTimer();
        thresholdTimer_.Interval(std::chrono::milliseconds(280));
        thresholdTimer_.Tick(
            [this](const auto&, const auto&)
            {
                thresholdTimer_.Stop();
                if (CanProcess(false) && !source_.empty() && operation_ != Operation::Original)
                {
                    ProcessImage(operation_);
                }
            }
        );
        statusTimer_ = DispatcherTimer();
        statusTimer_.Interval(std::chrono::seconds(1));
        statusTimer_.Tick(
            [this](const auto&, const auto&)
            {
                UpdateUi();
            }
        );
        statusTimer_.Start();
        window_.AppWindow().Closing(
            [this](const auto&, const auto& args)
            {
                if (!allowClose_)
                {
                    args.Cancel(true);
                    CloseAsync();
                }
            }
        );
        root_.Loaded(
            [this](const auto&, const auto&)
            {
                if (loaded_)
                {
                    return;
                }
                loaded_ = true;
                if (smoke_)
                {
                    Smoke();
                }
                else
                {
                    auto products = std::make_shared<std::vector<Product>>();
                    auto errors = std::make_shared<std::vector<std::string>>();
                    RunBackground(
                        L"正在恢复产品库……",
                        [this, products, errors]
                        {
                            *products =
                                LoadIndex(dataDirectory_ / L"product-library.json", *errors);
                        },
                        [this, products, errors]
                        {
                            products_ = std::move(*products);
                            RefreshProducts();
                            status_.Text(
                                L"产品库已就绪，失效目录：" + std::to_wstring(errors->size())
                            );
                        }
                    );
                }
            }
        );
        UpdateUi();
    }

    void MainWindow::Activate()
    {
        window_.Activate();
    }

    void MainWindow::RunBackground(
        std::wstring message, std::function<void()> work, std::function<void()> complete
    )
    {
        if (busy_ || closing_)
        {
            return;
        }
        busy_ = true;
        thresholdTimer_.Stop();
        status_.Text(message);
        UpdateUi();
        const auto weak = weak_from_this();
        const auto queue = dispatcher_;
        actionCancellation_ = std::stop_source();
        actionThread_ = std::jthread(
            [weak, queue, work = std::move(work), complete = std::move(complete)]
            {
                std::string error;
                try
                {
                    work();
                }
                catch (const winrt::hresult_error& failure)
                {
                    error = winrt::to_string(failure.message());
                }
                catch (const std::exception& failure)
                {
                    error = failure.what();
                }
                queue.TryEnqueue(
                    [weak, complete, error]
                    {
                        if (const auto self = weak.lock(); self && !self->closing_)
                        {
                            self->busy_ = false;
                            try
                            {
                                if (!error.empty())
                                {
                                    self->ShowError(error);
                                }
                                else if (complete)
                                {
                                    complete();
                                }
                                else
                                {
                                    self->status_.Text(L"操作完成");
                                }
                            }
                            catch (const std::exception& failure)
                            {
                                self->ShowError(failure.what());
                            }
                            catch (const winrt::hresult_error& failure)
                            {
                                self->ShowError(winrt::to_string(failure.message()));
                            }
                            self->UpdateUi();
                        }
                    }
                );
            }
        );
    }

    bool MainWindow::CanProcess(bool requireImage)
    {
        if (requireImage && source_.empty())
        {
            status_.Text(L"请先打开图像，或连接相机并采样。");
        }
        return !busy_ && !closing_ && !previewing_ && !automatic_
               && (!requireImage || !source_.empty());
    }

    void MainWindow::ShowError(const std::string& message)
    {
        status_.Text(L"操作失败：" + Wide(message));
        if (!smoke_)
        {
            Message(L"操作提示", Wide(message));
        }
    }

    winrt::fire_and_forget MainWindow::Message(std::wstring title, std::wstring message)
    {
        const auto lifetime = shared_from_this();
        if (dialogOpen_ || closing_)
        {
            co_return;
        }
        dialogOpen_ = true;
        try
        {
            ContentDialog dialog;
            auto host = root_.XamlRoot();
            if (imageToolWindow_ && GetForegroundWindow() == NativeHandle(imageToolWindow_))
            {
                if (const auto content = imageToolWindow_.Content(); content && content.XamlRoot())
                {
                    host = content.XamlRoot();
                }
            }
            dialog.XamlRoot(host);
            dialog.Title(PopupHeading(title, Symbol::Important));
            dialog.CloseButtonText(L"知道了");
            StyleOperationDialog(dialog);
            auto details = Scroll(Text(message));
            details.MaxHeight(280);
            dialog.Content(details);
            co_await dialog.ShowAsync();
        }
        catch (const winrt::hresult_error& error)
        {
            status_.Text(error.message());
        }
        dialogOpen_ = false;
    }

    winrt::fire_and_forget MainWindow::CloseAsync()
    {
        const auto lifetime = shared_from_this();
        if (closing_)
        {
            co_return;
        }
        closing_ = true;
        CloseImageToolWindow();
        thresholdTimer_.Stop();
        statusTimer_.Stop();
        deviceThread_.request_stop();
        actionThread_.request_stop();
        actionCancellation_.request_stop();
        ++deviceGeneration_;
        UpdateUi();
        co_await winrt::resume_background();
        if (actionThread_.joinable())
        {
            actionThread_.join();
        }
        robot_.Disconnect();
        if (deviceThread_.joinable())
        {
            deviceThread_.join();
        }
        std::string error;
        if (!smoke_)
        {
            try
            {
                preferences_.Save(dataDirectory_);
            }
            catch (const std::exception& failure)
            {
                error = failure.what();
            }
        }
        dispatcher_.TryEnqueue(
            [lifetime, error]
            {
                if (!error.empty())
                {
                    MessageBoxW(
                        lifetime->Handle(), Wide(error).c_str(), L"设置保存失败", MB_ICONERROR
                    );
                }
                lifetime->allowClose_ = true;
                lifetime->window_.Close();
            }
        );
    }

    void MainWindow::UpdateUi()
    {
        const bool idle = !busy_ && !closing_ && !previewing_ && !automatic_;
        const bool connected = robot_.IsConnected();
        for (const auto& control : staticControls_)
        {
            control.IsEnabled(idle);
        }
        for (const auto& control : robotControls_)
        {
            control.IsEnabled(idle && !connected);
        }
        for (const auto& control : runControls_)
        {
            control.IsEnabled(idle);
        }
        recipePage_.as<Control>().IsEnabled(idle);
        for (const auto& editor : featureEditors_)
        {
            editor.IsEnabled(idle);
        }
        historyView_.IsEnabled(!busy_ && !closing_);
        featureChecks_.at("UseTwinSimulation").IsEnabled(idle && !connected);
        startPreview_.IsEnabled(idle);
        stopPreview_.IsEnabled(!busy_ && !closing_ && previewing_);
        sample_.IsEnabled(!busy_ && !closing_ && previewing_ && !latestFrame_.empty());
        saveProduct_.IsEnabled(idle && measurement_ && measurement_->IsSingleTarget());
        connectRobot_.IsEnabled(idle && !connected);
        disconnectRobot_.IsEnabled(!busy_ && !closing_ && connected);
        autoStart_.IsEnabled(
            !busy_ && !closing_ && !automatic_ && connected && !products_.empty() && !workflowFault_
        );
        autoStop_.IsEnabled(!busy_ && !closing_ && automatic_);
        robotState_.Text(
            connected
                ? (robot_.ExecutionDomain() == "TwinSimulation" ? L"独立三维沙盘已连接 · 仅仿真"
                                                                : L"机器人 TCP 已连接")
                : (featureChecks_.at("UseTwinSimulation").IsChecked().Value() ? L"沙盘未连接"
                                                                              : L"机器人未连接")
        );
        const auto remote = robot_.RemoteState();
        bool remoteAlarm = false;
        if (connected && !remote.is_null())
        {
            const auto alarm = remote.value("alarm", std::string());
            const bool emergency = remote.value("emergencyStopped", false);
            remoteAlarm = emergency || !alarm.empty();
            twinState_.Text(
                L"沙盘：" + std::wstring(remote.value("liveMode", false) ? L"跟随平台" : L"未跟随")
                + (remote.value("paused", false) ? L" · 已暂停" : L" · 运行中")
                + (emergency ? L" · 急停" : L"") + L" · 在途 "
                + std::to_wstring(remote.value("inFlight", 0)) + L" · 仿真完成 "
                + std::to_wstring(remote.value("sorted", 0)) + L" · 仓位 " + L"A "
                + std::to_wstring(remote.at("bins").at(0).get<int>()) + L" / B "
                + std::to_wstring(remote.at("bins").at(1).get<int>()) + L" / C "
                + std::to_wstring(remote.at("bins").at(2).get<int>()) + L" · 机械臂 "
                + std::to_wstring(static_cast<int>(remote.value("robotProgress", 0.0) * 100)) + L"%"
                + (alarm.empty() ? L"" : L" · " + Wide(alarm))
            );
        }
        else
        {
            twinState_.Text(L"");
        }
        twinState_.Visibility(
            twinState_.Text().empty() ? Visibility::Collapsed : Visibility::Visible
        );
        workflowText_.Visibility(
            workflowText_.Text().empty() ? Visibility::Collapsed : Visibility::Visible
        );
        activity_.Text(
            workflowFault_ || remoteAlarm ? L"待处理"
            : busy_                       ? L"处理中"
            : automatic_                  ? L"自动识别中"
            : previewing_                 ? L"实时预览"
                                          : L"就绪"
        );
        UpdateStatusColors(connected, remoteAlarm);
        overviewValues_[0].Text(std::to_wstring(products_.size()));
        overviewValues_[1].Text(std::to_wstring(files_.size()));
        overviewValues_[2].Text(std::to_wstring(sampleCount_));
        overviewValues_[3].Text(std::to_wstring(sentCount_));
    }

    void MainWindow::InvalidateTraining()
    {
        lastYoloReport_ = nullptr;
        yoloResults_.Items().Clear();
        measurement_.reset();
        trainingOriginal_.release();
        measurementText_.Text(L"配置配方后测量，单目标可保存为产品类。");
    }

    void MainWindow::SetSource(cv::Mat image, std::wstring name)
    {
        source_ = std::move(image);
        sourceName_ = std::move(name);
        operation_ = Operation::Original;
        InvalidateTraining();
        fit_ = true;
        previewScroll_.ChangeView(0.0, 0.0, 1.0f, true);
        ShowImage(source_);
    }

    void MainWindow::ShowImage(const cv::Mat& image)
    {
        if (image.empty())
        {
            display_.release();
            previewImage_.Source(nullptr);
            emptyPreview_.Visibility(Visibility::Visible);
            return;
        }
        display_ = image.clone();
        cv::Mat bgra;
        if (image.channels() == 4)
        {
            bgra = image.clone();
            // WriteableBitmap 使用预乘透明度；图像算法保持原始像素。
            for (int row = 0; row < bgra.rows; ++row)
            {
                auto* pixels = bgra.ptr<cv::Vec4b>(row);
                for (int column = 0; column < bgra.cols; ++column)
                {
                    for (int channel = 0; channel < 3; ++channel)
                    {
                        pixels[column][channel] = static_cast<unsigned char>(
                            pixels[column][channel] * pixels[column][3] / 255
                        );
                    }
                }
            }
        }
        else
        {
            cv::cvtColor(
                image, bgra, image.channels() == 1 ? cv::COLOR_GRAY2BGRA : cv::COLOR_BGR2BGRA
            );
        }
        WriteableBitmap bitmap(image.cols, image.rows);
        auto access = bitmap.PixelBuffer().as<::Windows::Storage::Streams::IBufferByteAccess>();
        byte* destination = nullptr;
        winrt::check_hresult(access->Buffer(&destination));
        std::memcpy(destination, bgra.data, bgra.total() * bgra.elemSize());
        bitmap.Invalidate();
        previewImage_.Source(bitmap);
        emptyPreview_.Visibility(Visibility::Collapsed);
        sourceText_.Text(
            sourceName_ + L" · " + std::to_wstring(image.cols) + L" × "
            + std::to_wstring(image.rows) + L" · " + std::to_wstring(image.channels()) + L" 通道"
        );
        UpdateImageSize();
    }

    void MainWindow::UpdateImageSize()
    {
        if (display_.empty())
        {
            return;
        }
        double scale = 1;
        if (fit_ && previewScroll_.ViewportWidth() > 1 && previewScroll_.ViewportHeight() > 1)
        {
            scale = std::min(
                previewScroll_.ViewportWidth() / display_.cols,
                previewScroll_.ViewportHeight() / display_.rows
            );
        }
        previewImage_.Width(std::max(1.0, display_.cols * scale));
        previewImage_.Height(std::max(1.0, display_.rows * scale));
    }

    void MainWindow::ZoomImageAtPointer(
        const winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args
    )
    {
        if (display_.empty())
        {
            return;
        }
        const auto pointer = args.GetCurrentPoint(previewScroll_);
        const auto properties = pointer.Properties();
        const auto delta = properties.MouseWheelDelta();
        if (delta == 0 || properties.IsHorizontalMouseWheel())
        {
            return;
        }
        const double width = previewScroll_.ViewportWidth();
        const double height = previewScroll_.ViewportHeight();
        if (width <= 0 || height <= 0)
        {
            return;
        }
        args.Handled(true);

        const float currentZoom = previewScroll_.ZoomFactor();
        const auto steps = static_cast<double>(delta) / WHEEL_DELTA;
        const auto targetZoom = static_cast<float>(std::clamp(
            currentZoom * std::pow(1.18, steps),
            static_cast<double>(previewScroll_.MinZoomFactor()),
            static_cast<double>(previewScroll_.MaxZoomFactor())
        ));
        if (targetZoom == currentZoom)
        {
            return;
        }

        // 图片比视口小时居中，计算锚点时要扣除两侧的留白。
        const auto zoomOffset =
            [currentZoom,
             targetZoom](double position, double offset, double extent, double viewport)
        {
            const double oldMargin = std::max(0.0, (viewport - extent * currentZoom) / 2);
            const double anchor =
                std::clamp((position + offset - oldMargin) / currentZoom, 0.0, extent);
            const double newExtent = extent * targetZoom;
            return std::clamp(
                anchor * targetZoom - position, 0.0, std::max(0.0, newExtent - viewport)
            );
        };
        const auto position = pointer.Position();
        const auto x = zoomOffset(
            position.X, previewScroll_.HorizontalOffset(), previewImage_.ActualWidth(), width
        );
        const auto y = zoomOffset(
            position.Y, previewScroll_.VerticalOffset(), previewImage_.ActualHeight(), height
        );
        previewScroll_.ChangeView(x, y, targetZoom, true);
    }

    void MainWindow::SetFit(bool fit)
    {
        fit_ = fit;
        UpdateImageSize();
        previewScroll_.ChangeView(0.0, 0.0, 1.0f, true);
    }

    void MainWindow::ProcessImage(Operation operation)
    {
        if (!CanProcess())
        {
            return;
        }
        const auto input = source_;
        const auto recipe = preferences_.recipe;
        const auto templ = template_;
        auto result = std::make_shared<ImageResult>();
        RunBackground(
            L"正在执行 OpenCV 算法……",
            [=]
            {
                *result = Process(input, operation, recipe, templ);
            },
            [this, result, operation]
            {
                InvalidateTraining();
                operation_ = operation;
                ShowImage(result->image);
                status_.Text(
                    L"处理完成 · 目标数 " + std::to_wstring(result->stats.count) + L" · 总面积 "
                    + std::to_wstring(result->stats.total_area) + L" · 分数 "
                    + std::to_wstring(result->stats.score)
                );
                if (operation == Operation::Histogram)
                {
                    status_.Text(
                        L"灰度直方图 · 像素数 " + std::to_wstring(result->stats.pixel_count)
                        + L" · 均值 " + std::to_wstring(result->stats.mean) + L" · 标准差 "
                        + std::to_wstring(result->stats.deviation)
                    );
                }
                if (operation == Operation::Detect)
                {
                    manualRecords_.push_back(
                        {{"Time", Timestamp()},
                         {"Source", Utf8(sourceName_)},
                         {"Count", result->stats.count},
                         {"TotalArea", result->stats.total_area}}
                    );
                }
            }
        );
    }

    void MainWindow::MeasureImage()
    {
        if (!CanProcess())
        {
            return;
        }
        const auto input = source_.clone();
        const auto recipe = preferences_.recipe;
        auto result = std::make_shared<Measurement>();
        RunBackground(
            L"正在测量产品轮廓……",
            [=]
            {
                *result = Measure(input, recipe);
            },
            [this, input, recipe, result]
            {
                trainingOriginal_ = input;
                trainingRecipe_ = recipe;
                measurement_ = *result;
                ShowImage(result->annotated);
                measurementText_.Text(
                    L"目标数 " + std::to_wstring(result->stats.count) + L" · 面积 "
                    + std::to_wstring(result->stats.area) + L" px² · 周长 "
                    + std::to_wstring(result->stats.perimeter) + L" px"
                );
                status_.Text(
                    result->IsSingleTarget() ? L"单目标测量完成，可以保存产品类。"
                                             : L"要求恰好一个有效目标。"
                );
            }
        );
    }

    void MainWindow::SyncThreshold()
    {
        syncThreshold_ = true;
        threshold_.Value(preferences_.recipe.threshold);
        thresholdValue_.Value(preferences_.recipe.threshold);
        invert_.IsChecked(preferences_.recipe.invert != 0);
        syncThreshold_ = false;
    }

    void MainWindow::SetThreshold(int value)
    {
        if (syncThreshold_ || !CanProcess(false))
        {
            return;
        }
        auto candidate = preferences_.recipe;
        candidate.threshold = std::clamp(value, 0, 255);
        if (candidate.segmentation == 1 && candidate.threshold > candidate.threshold_upper)
        {
            SyncThreshold();
            status_.Text(L"灰度区间下限不能大于上限，请在视觉配方中调整。");
            return;
        }
        preferences_.recipe = candidate;
        SyncThreshold();
        LoadRecipeFields();
        InvalidateTraining();
        thresholdTimer_.Stop();
        thresholdTimer_.Start();
    }
}
