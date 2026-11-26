#include "MainWindow.h"

#include <opencv2/videoio.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>

namespace DigitalTwin::UI
{
    namespace
    {
        int IntegerValue(const NumberBox& box)
        {
            const auto value = box.Value();
            if (!std::isfinite(value) || std::trunc(value) != value || value < 0 || value > 65535)
            {
                throw std::invalid_argument(
                    "Please enter a valid integer for port, timeout or camera dimensions"
                );
            }
            return static_cast<int>(value);
        }

        std::unique_ptr<cv::VideoCapture> OpenCamera(
            const Preferences& preferences, int width, int height
        )
        {
            const auto devices = DiscoverCameras();
            const auto found = std::find_if(
                devices.begin(),
                devices.end(),
                [&](const auto& device)
                {
                    return CameraIdentity(device.deviceId) == CameraIdentity(preferences.cameraId);
                }
            );
            if (preferences.cameraId.empty() || found == devices.end())
            {
                throw std::runtime_error(
                    "Selected camera is unavailable; scan and select the device again"
                );
            }
            if (found->index < 0)
            {
                throw std::runtime_error(
                    "Selected camera requires a vendor SDK or compatible DirectShow driver"
                );
            }
            auto camera = std::make_unique<cv::VideoCapture>(found->index, cv::CAP_DSHOW);
            if (!camera->isOpened())
            {
                throw std::runtime_error("Unable to open selected DirectShow camera");
            }
            if (width > 0)
            {
                camera->set(cv::CAP_PROP_FRAME_WIDTH, width);
            }
            if (height > 0)
            {
                camera->set(cv::CAP_PROP_FRAME_HEIGHT, height);
            }
            return camera;
        }
    }

    Preferences MainWindow::ReadAutomationFields()
    {
        auto preferences = preferences_;
        preferences.host = winrt::to_string(host_.Text());
        preferences.port = IntegerValue(port_);
        preferences.areaTolerance = areaTolerance_.Value();
        preferences.perimeterTolerance = perimeterTolerance_.Value();
        preferences.samplingHz = samplingHz_.Value();
        preferences.connectTimeout = IntegerValue(connectTimeout_);
        preferences.sendTimeout = IntegerValue(sendTimeout_);
        preferences.productDirectory = std::wstring(productDirectory_.Text());
        preferences.useTwinSimulation = featureChecks_.at("UseTwinSimulation").IsChecked().Value();
        preferences.useImageSequence = featureChecks_.at("UseImageSequence").IsChecked().Value();
        preferences.imageSequenceDirectory =
            std::wstring(featureText_.at("SequenceDirectory").Text());
        preferences.requireRobotFeedback =
            preferences.useTwinSimulation
            || featureChecks_.at("RequireRobotFeedback").IsChecked().Value();
        preferences.stableFrames = IntegerValue(featureNumbers_.at("StableFrames"));
        preferences.feedbackTimeout = IntegerValue(featureNumbers_.at("FeedbackTimeout"));
        preferences.completionTimeout = IntegerValue(featureNumbers_.at("CompletionTimeout"));
        preferences.telemetryEnabled = featureChecks_.at("TelemetryEnabled").IsChecked().Value();
        const auto index = camerasView_.SelectedIndex();
        if (index >= 0 && static_cast<std::size_t>(index) < cameras_.size())
        {
            preferences.cameraIndex = cameras_[index].index;
            preferences.cameraName = cameras_[index].name;
            preferences.cameraId = cameras_[index].deviceId;
        }
        return preferences;
    }

    void MainWindow::DiscoverDevices()
    {
        if (!CanProcess(false))
        {
            return;
        }
        auto devices = std::make_shared<std::vector<CameraInfo>>();
        RunBackground(
            L"正在扫描相机……",
            [=]
            {
                *devices = DiscoverCameras();
            },
            [this, devices]
            {
                cameras_ = std::move(*devices);
                camerasView_.Items().Clear();
                int selected = -1;
                for (std::size_t index = 0; index < cameras_.size(); ++index)
                {
                    camerasView_.Items().Append(winrt::box_value(cameras_[index].name));
                    if (CameraIdentity(cameras_[index].deviceId)
                        == CameraIdentity(preferences_.cameraId))
                    {
                        selected = static_cast<int>(index);
                    }
                }
                if (selected < 0 && preferences_.cameraId.empty() && !cameras_.empty())
                {
                    selected = 0;
                }
                camerasView_.SelectedIndex(selected);
                status_.Text(
                    L"发现 " + std::to_wstring(cameras_.size())
                    + L" 个 DirectShow 相机。专用工业相机需要厂商 SDK 或兼容驱动。"
                );
            }
        );
    }

    void MainWindow::StartPreview()
    {
        if (!CanProcess(false))
        {
            return;
        }
        if (camerasView_.SelectedIndex() < 0)
        {
            status_.Text(L"请先扫描并选择相机。");
            return;
        }
        preferences_ = ReadAutomationFields();
        const auto preferences = preferences_;
        const int width = IntegerValue(cameraWidth_);
        const int height = IntegerValue(cameraHeight_);
        const auto generation = ++deviceGeneration_;
        previewing_ = true;
        framePending_ = false;
        InvalidateTraining();
        UpdateUi();
        const auto weak = weak_from_this();
        deviceThread_ = std::jthread(
            [weak, preferences, width, height, generation](std::stop_token stop)
            {
                std::string error;
                try
                {
                    auto camera = OpenCamera(preferences, width, height);
                    while (!stop.stop_requested())
                    {
                        cv::Mat frame;
                        if (!camera->read(frame) || frame.empty())
                        {
                            throw std::runtime_error("Camera frame read failed");
                        }
                        if (const auto self = weak.lock(); self && !stop.stop_requested())
                        {
                            self->PostPreview(std::move(frame), generation);
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                }
                catch (const std::exception& failure)
                {
                    if (!stop.stop_requested())
                    {
                        error = failure.what();
                    }
                }
                if (const auto self = weak.lock())
                {
                    self->dispatcher_.TryEnqueue(
                        [weak, generation, error]
                        {
                            if (const auto window = weak.lock())
                            {
                                window->FinishDevice(generation, error);
                            }
                        }
                    );
                }
            }
        );
    }

    void MainWindow::PostPreview(cv::Mat frame, unsigned int generation)
    {
        if (framePending_.exchange(true))
        {
            return;
        }
        const auto weak = weak_from_this();
        if (!dispatcher_.TryEnqueue(
                [weak, frame = std::move(frame), generation]
                {
                    if (const auto self = weak.lock())
                    {
                        self->framePending_ = false;
                        if (!self->closing_ && self->previewing_
                            && self->deviceGeneration_ == generation)
                        {
                            self->latestFrame_ = frame;
                            self->sourceName_ = L"相机实时预览";
                            self->ShowImage(frame);
                            self->UpdateUi();
                        }
                    }
                }
            ))
        {
            framePending_ = false;
        }
    }

    void MainWindow::FinishDevice(unsigned int generation, const std::string& error)
    {
        if (closing_ || generation != deviceGeneration_)
        {
            return;
        }
        if (automatic_ && (!error.empty() || !robot_.IsConnected()))
        {
            workflowFault_ = true;
        }
        if (telemetry_)
        {
            telemetry_->SetSession(false, products_);
        }
        previewing_ = false;
        automatic_ = false;
        if (!latestFrame_.empty())
        {
            source_ = latestFrame_;
        }
        if (!error.empty())
        {
            ShowError(error);
        }
        else
        {
            status_.Text(L"采集已停止");
        }
        UpdateUi();
    }

    void MainWindow::StopDevices()
    {
        if (busy_ || closing_ || (!previewing_ && !automatic_))
        {
            return;
        }
        if (automatic_)
        {
            workflowFault_ = true;
            workflowText_.Text(L"人工停止后请确认未决工件，处理完成后复位并重新连接。");
        }
        deviceThread_.request_stop();
        const auto generation = ++deviceGeneration_;
        RunBackground(
            L"正在停止采集并等待当前帧完成……",
            [this]
            {
                if (deviceThread_.joinable())
                {
                    deviceThread_.join();
                }
            },
            [this, generation]
            {
                FinishDevice(generation, {});
            }
        );
    }

    void MainWindow::SampleFrame()
    {
        if (!previewing_ || latestFrame_.empty() || busy_ || closing_)
        {
            return;
        }
        const auto image = latestFrame_.clone();
        deviceThread_.request_stop();
        const auto generation = ++deviceGeneration_;
        RunBackground(
            L"正在结束预览并保留采样图像……",
            [this]
            {
                if (deviceThread_.joinable())
                {
                    deviceThread_.join();
                }
            },
            [this, generation, image]
            {
                FinishDevice(generation, {});
                SetSource(image, L"相机采样");
                ++sampleCount_;
                status_.Text(L"已采样，可以处理图像或测量产品。");
            }
        );
    }

    void MainWindow::CaptureProduct()
    {
        if (!CanProcess(false) || camerasView_.SelectedIndex() < 0)
        {
            status_.Text(L"请先扫描并选择相机。");
            return;
        }
        preferences_ = ReadAutomationFields();
        const auto preferences = preferences_;
        const int width = IntegerValue(cameraWidth_);
        const int height = IntegerValue(cameraHeight_);
        auto image = std::make_shared<cv::Mat>();
        RunBackground(
            L"正在拍照……",
            [=]
            {
                auto camera = OpenCamera(preferences, width, height);
                if (!camera->read(*image) || image->empty())
                {
                    throw std::runtime_error("Camera frame read failed");
                }
            },
            [this, image]
            {
                SetSource(std::move(*image), L"拍照建档");
                ++sampleCount_;
                MeasureImage();
            }
        );
    }

    void MainWindow::ConnectRobot()
    {
        if (!CanProcess(false))
        {
            return;
        }
        const auto preferences = ReadAutomationFields();
        preferences.ValidateAutomation();
        preferences_ = preferences;
        const auto products = products_;
        RunBackground(
            L"正在连接机器人……",
            [this, preferences, products]
            {
                preferences.Save(dataDirectory_);
                robot_.Connect(preferences, actionCancellation_.get_token());
                try
                {
                    robot_.Prepare(products, preferences, actionCancellation_.get_token());
                }
                catch (...)
                {
                    robot_.Disconnect();
                    throw;
                }
            },
            [this]
            {
                status_.Text(
                    robot_.ExecutionDomain() == "TwinSimulation"
                        ? L"沙盘已连接，请在沙盘勾选跟随平台并映射 A / B / C 料仓。"
                        : L"机器人 TCP 已连接"
                );
            }
        );
    }

    void MainWindow::DisconnectRobot()
    {
        if (busy_ || closing_)
        {
            return;
        }
        deviceThread_.request_stop();
        const auto generation = ++deviceGeneration_;
        RunBackground(
            L"正在停止采样并断开机器人……",
            [this]
            {
                robot_.Disconnect();
                if (deviceThread_.joinable())
                {
                    deviceThread_.join();
                }
            },
            [this, generation]
            {
                FinishDevice(generation, {});
                status_.Text(L"机器人已断开");
            }
        );
    }

    void MainWindow::StartAutomatic()
    {
        if (busy_ || closing_ || automatic_)
        {
            return;
        }
        if (workflowFault_)
        {
            throw std::invalid_argument("请先现场处理未决产品，再复位异常并重新连接执行端");
        }
        if (!robot_.IsConnected() || products_.empty())
        {
            throw std::invalid_argument("请先加载产品库并连接执行端");
        }
        if (previewing_)
        {
            deviceThread_.request_stop();
            ++deviceGeneration_;
            RunBackground(
                L"正在停止预览并切换自动识别……",
                [this]
                {
                    if (deviceThread_.joinable())
                    {
                        deviceThread_.join();
                    }
                },
                [this]
                {
                    previewing_ = false;
                    StartAutomatic();
                }
            );
            return;
        }
        const auto preferences = ReadAutomationFields();
        preferences.ValidateAutomation();
        ValidateRecognitionProducts(products_);
        if (std::any_of(
                products_.begin(),
                products_.end(),
                [&](const auto& product)
                {
                    return product.width != products_.front().width
                           || product.height != products_.front().height;
                }
            ))
        {
            throw std::invalid_argument("当前产品库的参考分辨率必须一致");
        }
        if (preferences.engine != "Contour")
        {
            ValidateYoloAutomation(preferences, products_);
        }
        if (!preferences.useTwinSimulation && !preferences.useImageSequence
            && camerasView_.SelectedIndex() < 0)
        {
            throw std::invalid_argument("当前输入方式需要扫描并选择相机");
        }
        preferences_ = preferences;
        const auto products = products_;
        const int width = products.front().width;
        const int height = products.front().height;
        logPath_ = dataDirectory_ / L"run-logs" / (L"run_" + Wide(NewId()) + L".jsonl");
        const auto log = logPath_;
        const auto generation = ++deviceGeneration_;
        automatic_ = true;
        sampleCount_ = 0;
        matchCount_ = 0;
        sentCount_ = 0;
        runsView_.Items().Clear();
        automaticRecords_.clear();
        continuousResults_.Items().Clear();
        lastMessage_.Text(L"");
        InvalidateTraining();
        workflowText_.Text(
            preferences.useTwinSimulation && !preferences.useImageSequence
                ? L"产品库样本循环仿真，无需相机；每件只提交一次。"
                : L"请先清空工位，等待稳定空场确认。"
        );
        if (!smoke_ && preferences.telemetryEnabled && !telemetry_)
        {
            telemetry_ = std::make_unique<TelemetryPublisher>();
        }
        if (telemetry_)
        {
            telemetry_->SetEnabled(preferences.telemetryEnabled);
            telemetry_->SetSession(true, products);
        }
        UpdateUi();
        const auto weak = weak_from_this();
        deviceThread_ = std::jthread(
            [weak, preferences, products, width, height, log, generation](std::stop_token stop)
            {
                std::string error;
                try
                {
                    const auto self = weak.lock();
                    if (!self)
                    {
                        return;
                    }
                    preferences.Save(self->dataDirectory_);
                    self->robot_.Prepare(products, preferences, stop);
                    std::unique_ptr<cv::VideoCapture> camera;
                    FrameInput input;
                    if (preferences.useImageSequence)
                    {
                        input = ImageSequenceInput(preferences.imageSequenceDirectory);
                    }
                    else if (preferences.useTwinSimulation)
                    {
                        input = ProductSampleInput(products, preferences.stableFrames);
                    }
                    else
                    {
                        camera = OpenCamera(preferences, width, height);
                        input.capture = [&]
                        {
                            cv::Mat frame;
                            if (!camera->read(frame))
                            {
                                throw std::runtime_error("相机读取失败");
                            }
                            return frame;
                        };
                    }
                    RunSorting(
                        std::move(input),
                        products,
                        preferences,
                        self->robot_,
                        log,
                        [weak, generation](AutomaticSample sample, cv::Mat frame)
                        {
                            if (const auto window = weak.lock())
                            {
                                if (window->telemetry_)
                                {
                                    window->telemetry_->Publish(sample);
                                }
                                window->dispatcher_.TryEnqueue(
                                    [weak,
                                     sample = std::move(sample),
                                     frame = std::move(frame),
                                     generation]() mutable
                                    {
                                        if (const auto ui = weak.lock();
                                            ui && !ui->closing_
                                            && ui->deviceGeneration_ == generation)
                                        {
                                            ui->RecordSample(std::move(sample), std::move(frame));
                                        }
                                    }
                                );
                            }
                        },
                        stop,
                        [weak, generation](std::string state)
                        {
                            if (const auto window = weak.lock())
                            {
                                window->dispatcher_.TryEnqueue(
                                    [weak, generation, state]
                                    {
                                        if (const auto ui = weak.lock();
                                            ui && !ui->closing_
                                            && ui->deviceGeneration_ == generation)
                                        {
                                            ui->workflowText_.Text(Wide(state));
                                        }
                                    }
                                );
                            }
                        }
                    );
                }
                catch (const std::exception& failure)
                {
                    if (const auto self = weak.lock())
                    {
                        self->robot_.Disconnect();
                    }
                    if (!stop.stop_requested())
                    {
                        error = failure.what();
                    }
                }
                if (const auto self = weak.lock())
                {
                    self->dispatcher_.TryEnqueue(
                        [weak, generation, error]
                        {
                            if (const auto ui = weak.lock())
                            {
                                ui->FinishDevice(generation, error);
                            }
                        }
                    );
                }
            }
        );
    }

    void MainWindow::RecordSample(AutomaticSample sample, cv::Mat frame)
    {
        ++sampleCount_;
        if (sample.decision.status == RecognitionStatus::Recognized)
        {
            ++matchCount_;
        }
        if (sample.sent)
        {
            ++sentCount_;
        }
        latestFrame_ = std::move(frame);
        source_ = latestFrame_;
        sourceName_ = L"自动识别";
        ShowImage(sample.decision.display);
        auto row = Panel();
        row.Children().Append(
            Text(L"#" + std::to_wstring(sample.sequence) + L" · " + Wide(sample.time), 12)
        );
        row.Children().Append(Text(Wide(sample.decision.description)));
        row.Children().Append(Text(Wide(sample.workflowState + " · 件 " + sample.itemId), 12));
        workflowText_.Text(
            L"采样 " + std::to_wstring(sampleCount_) + L" 帧 · 匹配 " + std::to_wstring(matchCount_)
            + L" 帧 · 已提交 " + std::to_wstring(sentCount_) + L" 件 · "
            + Wide(sample.workflowState)
        );
        if (sample.sent)
        {
            lastMessage_.Text(Wide(sample.message));
        }
        continuousResults_.Items().Clear();
        if (!sample.decision.yoloEvidence.is_null())
        {
            for (const auto& target : sample.decision.yoloEvidence.at("Targets"))
            {
                const auto& detection = target.at("Detection");
                continuousResults_.Items().Append(Text(
                    L"轨迹 " + std::to_wstring(target.at("TrackId").get<std::int64_t>()) + L" · "
                        + Wide(detection.at("Name").get<std::string>()) + L" · "
                        + std::to_wstring(
                            static_cast<int>(detection.at("Confidence").get<double>() * 100)
                        )
                        + L"%\n像素框 (" + std::to_wstring(detection.at("X").get<int>()) + L", "
                        + std::to_wstring(detection.at("Y").get<int>()) + L") · "
                        + std::to_wstring(detection.at("Width").get<int>()) + L" × "
                        + std::to_wstring(detection.at("Height").get<int>()),
                    12
                ));
            }
        }
        runsView_.Items().InsertAt(0, row);
        automaticRecords_.push_back(sample.ToJson());
        if (runsView_.Items().Size() > 300)
        {
            runsView_.Items().RemoveAtEnd();
            automaticRecords_.erase(automaticRecords_.begin());
        }
        status_.Text(Wide(sample.decision.description + " · " + sample.workflowState));
        UpdateUi();
    }
}
