#include "MainWindow.h"

#include <ShObjIdl.h>
#include <robuffer.h>
#include <opencv2/imgproc.hpp>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <cstring>

namespace DigitalTwin::UI
{
    namespace
    {
        int Integer(const NumberBox& box)
        {
            const double value = box.Value();
            if (!std::isfinite(value) || value != std::trunc(value) || value < 0 || value > 1e9)
            {
                throw std::invalid_argument("请输入有效整数");
            }
            return static_cast<int>(value);
        }

        WriteableBitmap Preview(const cv::Mat& image)
        {
            cv::Mat pixels;
            cv::cvtColor(image, pixels, cv::COLOR_BGR2BGRA);
            WriteableBitmap bitmap(image.cols, image.rows);
            auto access = bitmap.PixelBuffer().as<::Windows::Storage::Streams::IBufferByteAccess>();
            byte* destination = nullptr;
            winrt::check_hresult(access->Buffer(&destination));
            std::memcpy(destination, pixels.data, pixels.total() * pixels.elemSize());
            bitmap.Invalidate();
            return bitmap;
        }

        std::wstring DateText(int daysAgo)
        {
            const auto time = std::time(nullptr) - static_cast<std::time_t>(daysAgo) * 86400;
            std::tm local;
            localtime_s(&local, &time);
            wchar_t value[32] = {};
            std::wcsftime(value, 32, L"%Y-%m-%d", &local);
            return value;
        }

        std::wstring OutcomeTitle(const Json& item)
        {
            const auto outcome = item.value("Outcome", "Unknown");
            if (outcome == "Completed")
            {
                return item.value("ExecutionDomain", "RobotTcp") == "TwinSimulation"
                           ? L"沙盘仿真完成"
                           : L"机器人确认完成";
            }
            if (outcome == "Sent")
            {
                return L"已发送，未确认完成";
            }
            if (outcome == "Failed")
            {
                return L"异常待处理";
            }
            return outcome == "Observing" ? L"待识别 / 待确认" : L"结果未知";
        }

        std::wstring DetectionText(const Json& detection)
        {
            return L"类别 " + std::to_wstring(detection.at("ClassId").get<int>()) + L" · "
                   + Wide(detection.at("Name").get<std::string>()) + L" · 置信度 "
                   + std::to_wstring(
                       static_cast<int>(detection.at("Confidence").get<double>() * 100)
                   )
                   + L"%\n像素框：(" + std::to_wstring(detection.at("X").get<int>()) + L", "
                   + std::to_wstring(detection.at("Y").get<int>()) + L") · "
                   + std::to_wstring(detection.at("Width").get<int>()) + L" × "
                   + std::to_wstring(detection.at("Height").get<int>()) + L" · 角度 "
                   + std::to_wstring(detection.at("Angle").get<double>()) + L" rad · "
                   + std::to_wstring(detection.at("Keypoints").size()) + L" 个关键点";
        }
    }

    TextBox MainWindow::FeatureText(StackPanel panel, const std::string& key, const wchar_t* title)
    {
        TextBox box;
        box.Header(winrt::box_value(title));
        box.MinWidth(180);
        box.HorizontalAlignment(HorizontalAlignment::Stretch);
        featureText_.emplace(key, box);
        panel.Children().Append(box);
        return box;
    }

    NumberBox MainWindow::FeatureNumber(
        StackPanel panel,
        const std::string& key,
        const wchar_t* title,
        double minimum,
        double maximum,
        double value,
        double step
    )
    {
        NumberBox box;
        box.Header(winrt::box_value(title));
        box.Minimum(minimum);
        box.Maximum(maximum);
        box.Value(value);
        box.SmallChange(step);
        box.Width(150);
        box.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Inline);
        featureNumbers_.emplace(key, box);
        panel.Children().Append(box);
        return box;
    }

    CheckBox MainWindow::FeatureCheck(
        StackPanel panel, const std::string& key, const wchar_t* title
    )
    {
        CheckBox box;
        box.Content(winrt::box_value(title));
        featureChecks_.emplace(key, box);
        panel.Children().Append(box);
        return box;
    }

    fs::path MainWindow::PickDataFile(
        const wchar_t* title, const wchar_t* filter, bool inToolWindow
    )
    {
        winrt::com_ptr<IFileOpenDialog> dialog;
        winrt::check_hresult(CoCreateInstance(
            CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.put())
        ));
        winrt::check_hresult(dialog->SetTitle(title));
        const COMDLG_FILTERSPEC formats[] = {{title, filter}};
        winrt::check_hresult(dialog->SetFileTypes(1, formats));
        const auto owner =
            inToolWindow && imageToolWindow_ ? NativeHandle(imageToolWindow_) : Handle();
        const auto status = dialog->Show(owner);
        if (status == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        {
            return {};
        }
        winrt::check_hresult(status);
        winrt::com_ptr<IShellItem> item;
        winrt::check_hresult(dialog->GetResult(item.put()));
        PWSTR path = nullptr;
        winrt::check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
        fs::path result(path);
        CoTaskMemFree(path);
        return result;
    }

    void MainWindow::BuildModelFields(StackPanel panel, const std::string& prefix)
    {
        auto modelPath = Panel();
        auto model = FeatureText(modelPath, prefix + ".ModelPath", L"ONNX 模型");
        auto chooseModel = Command(
            L"选择模型",
            [this, prefix]
            {
                const auto path = PickDataFile(L"选择 ONNX 模型", L"*.onnx", prefix == "popup");
                if (!path.empty())
                {
                    featureText_.at(prefix + ".ModelPath").Text(path.wstring());
                }
            }
        );
        chooseModel.HorizontalAlignment(HorizontalAlignment::Left);
        panel.Children().Append(ResponsivePair(
            modelPath, chooseModel, 300, {1, GridUnitType::Star}, GridLengthHelper::Auto()
        ));

        auto labelsPath = Panel();
        auto labels = FeatureText(labelsPath, prefix + ".LabelsPath", L"类别表（留空使用 COCO）");
        ToolTipService::SetToolTip(labels, winrt::box_value(L"UTF-8 文本，每行一个类别。"));
        auto chooseLabels = Command(
            L"选择类别表",
            [this, prefix]
            {
                const auto path = PickDataFile(L"选择类别表", L"*.txt;*.names", prefix == "popup");
                if (!path.empty())
                {
                    featureText_.at(prefix + ".LabelsPath").Text(path.wstring());
                }
            }
        );
        chooseLabels.HorizontalAlignment(HorizontalAlignment::Left);
        panel.Children().Append(ResponsivePair(
            labelsPath, chooseLabels, 300, {1, GridUnitType::Star}, GridLengthHelper::Auto()
        ));
        const auto changed = [this, prefix](const auto&, const auto&)
        {
            if (prefix == "automatic" && !syncingFeatures_)
            {
                auto& model = automaticYoloDraft_["Model"];
                const auto path = winrt::to_string(featureText_.at("automatic.ModelPath").Text());
                const auto labels =
                    winrt::to_string(featureText_.at("automatic.LabelsPath").Text());
                const auto task = featureChoices_.at("automatic.Task").SelectedIndex();
                if (model.value("ModelPath", std::string()) == path
                    && model.value("LabelsPath", std::string()) == labels
                    && model.value("Task", 0) == task)
                {
                    return;
                }
                model["ModelPath"] = path;
                model["LabelsPath"] = labels;
                model["Task"] = task;
                automaticYoloDraft_["Mappings"] = Json::array();
                RefreshMappings();
                status_.Text(L"模型或类别定义已更换，请重新核对类别映射。");
            }
        };
        model.TextChanged(changed);
        labels.TextChanged(changed);
        auto numbers = Panel(true);
        FeatureNumber(numbers, prefix + ".InputSize", L"输入边长", 32, 2048, 640, 32).Width(126);
        FeatureNumber(numbers, prefix + ".Confidence", L"置信度阈值", .0001, 1, .25, .05)
            .Width(126);
        FeatureNumber(numbers, prefix + ".Iou", L"NMS IoU", .0001, 1, .5, .05).Width(126);
        panel.Children().Append(Scroll(numbers, true));
        ComboBox task;
        task.Header(winrt::box_value(L"任务"));
        task.MinWidth(240);
        for (const auto* name :
             {L"自动判断",
              L"目标检测",
              L"实例分割",
              L"姿态关键点",
              L"旋转框",
              L"图像分类",
              L"语义分割"})
        {
            task.Items().Append(winrt::box_value(name));
        }
        task.SelectedIndex(0);
        task.SelectionChanged(changed);
        featureChoices_.emplace(prefix + ".Task", task);
        panel.Children().Append(task);
    }

    Json MainWindow::ReadModelFields(const std::string& prefix)
    {
        Json settings = {
            {"ModelPath", winrt::to_string(featureText_.at(prefix + ".ModelPath").Text())},
            {"LabelsPath", winrt::to_string(featureText_.at(prefix + ".LabelsPath").Text())},
            {"InputSize", Integer(featureNumbers_.at(prefix + ".InputSize"))},
            {"Confidence", featureNumbers_.at(prefix + ".Confidence").Value()},
            {"Iou", featureNumbers_.at(prefix + ".Iou").Value()},
            {"Task", featureChoices_.at(prefix + ".Task").SelectedIndex()}
        };
        ValidateYoloModel(settings, false);
        return settings;
    }

    void MainWindow::LoadModelFields(const std::string& prefix, const Json& settings)
    {
        featureText_.at(prefix + ".ModelPath")
            .Text(Wide(settings.at("ModelPath").get<std::string>()));
        featureText_.at(prefix + ".LabelsPath")
            .Text(Wide(settings.value("LabelsPath", std::string())));
        for (const auto* key : {"InputSize", "Confidence", "Iou"})
        {
            featureNumbers_.at(prefix + "." + key).Value(settings.at(key).get<double>());
        }
        featureChoices_.at(prefix + ".Task").SelectedIndex(settings.at("Task").get<int>());
    }

    FrameworkElement MainWindow::BuildYolo()
    {
        auto panel = Panel();
        panel.Children().Append(Text(L"YOLO 识别", 28));
        panel.Children().Append(Text(L"对当前图像识别。标注图可在工作区保存。", 13));
        auto actions = Panel(true);
        actions.Children().Append(Command(
            L"运行 YOLO 识别",
            [this]
            {
                RunYolo();
            },
            true,
            CommandAppearance::Primary
        ));
        actions.Children().Append(Command(
            L"保存 YOLO 参数",
            [this]
            {
                ApplyYolo();
            }
        ));
        actions.Children().Append(Command(
            L"撤销参数编辑",
            [this]
            {
                syncingFeatures_ = true;
                LoadModelFields("manual", manualYolo_);
                syncingFeatures_ = false;
            }
        ));
        panel.Children().Append(Scroll(actions, true));

        auto editor = Panel();
        editor.Children().Append(Text(L"模型参数", 18));
        BuildModelFields(editor, "manual");
        ContentControl settings;
        settings.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        settings.Content(Card(editor));
        featureEditors_.push_back(settings);

        auto results = Panel();
        results.Children().Append(Text(L"识别结果", 18));
        results.Children().Append(Text(L"类别、置信度、像素框和角度", 13));
        yoloResults_.MinHeight(96);
        yoloResults_.MaxHeight(360);
        results.Children().Append(yoloResults_);
        results.Children().Append(Command(
            L"导出 YOLO JSON",
            [this]
            {
                ExportYolo();
            }
        ));
        panel.Children().Append(ResponsivePair(
            settings, Card(results), 840, {3, GridUnitType::Star}, {2, GridUnitType::Star}
        ));
        return Scroll(panel);
    }

    void MainWindow::OpenYoloTool()
    {
        const auto title = L"YOLO 识别参数";
        const bool alreadyOpen =
            yoloToolBody_ && imageToolWindow_ && imageToolWindow_.Content() == yoloToolBody_;
        if (!yoloToolBody_)
        {
            auto editor = Panel();
            editor.Children().Append(PopupHeading(title, Symbol::ViewAll));
            BuildModelFields(editor, "popup");
            editor.Children().Append(Command(
                L"运行 YOLO 识别",
                [this]
                {
                    if (source_.empty())
                    {
                        throw std::invalid_argument("请先在工作区打开图像或采样");
                    }
                    const auto model = ReadModelFields("popup");
                    ValidateYoloModel(model);
                    CloseImageToolWindow();
                    RunYolo(model);
                },
                true,
                CommandAppearance::Primary
            ));
            yoloToolBody_ = ImageToolBody(editor);
        }
        if (!alreadyOpen)
        {
            LoadModelFields("popup", manualYolo_);
        }
        ShowImageToolWindow(title, yoloToolBody_, 520);
    }

    FrameworkElement MainWindow::BuildExecutionOptions(const UIElement& connectionFields)
    {
        auto panel = Panel();
        panel.Children().Append(Text(L"执行模式", 18));
        FeatureCheck(panel, "UseTwinSimulation", L"连接独立三维沙盘（仅仿真）");
        FeatureCheck(panel, "UseImageSequence", L"自定义图片回放");
        FeatureCheck(panel, "RequireRobotFeedback", L"机器人 v2 执行反馈");
        auto input = Panel();
        FeatureText(input, "SequenceDirectory", L"图片回放目录（可选，按文件名依次读取）");
        input.Children().Append(Command(
            L"选择回放目录",
            [this]
            {
                const auto path = PickFolder();
                if (!path.empty())
                {
                    featureText_.at("SequenceDirectory").Text(path.wstring());
                }
            }
        ));
        Expander sequenceOptions;
        sequenceOptions.Header(winrt::box_value(L"输入、到料与反馈超时"));
        auto detail = Panel();
        detail.Children().Append(input);
        auto values = Panel(true);
        FeatureNumber(values, "StableFrames", L"稳定采样数", 1, 20, 3).Width(118);
        FeatureNumber(values, "FeedbackTimeout", L"接收超时 s", 1, 60, 5).Width(118);
        FeatureNumber(values, "CompletionTimeout", L"完成超时 s", 1, 600, 30).Width(118);
        detail.Children().Append(Scroll(values, true));
        const auto telemetry =
            FeatureCheck(detail, "TelemetryEnabled", L"同步到独立三维沙盘（只读遥测，可关闭）");
        const auto telemetryChanged = [this](const auto&, const auto&)
        {
            if (syncingFeatures_)
            {
                return;
            }
            preferences_.telemetryEnabled =
                featureChecks_.at("TelemetryEnabled").IsChecked().Value();
            if (telemetry_)
            {
                telemetry_->SetEnabled(preferences_.telemetryEnabled);
                telemetry_->SetSession(automatic_, products_);
            }
        };
        telemetry.Checked(telemetryChanged);
        telemetry.Unchecked(telemetryChanged);
        sequenceOptions.Content(detail);
        sequenceOptions.HorizontalAlignment(HorizontalAlignment::Stretch);
        sequenceOptions.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        panel.Children().Append(sequenceOptions);
        Expander connection;
        connection.Header(winrt::box_value(L"机器人 TCP 与采样参数"));
        connection.HorizontalAlignment(HorizontalAlignment::Stretch);
        connection.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        connection.Content(connectionFields);
        panel.Children().Append(connection);
        auto actions = Panel(true);
        actions.Children().Append(Command(
            L"现场处理完成，复位异常",
            [this]
            {
                if (!automatic_ && !busy_)
                {
                    workflowFault_ = false;
                    workflowText_.Text(L"异常已复位；请重新连接并清空工位后启动。");
                    UpdateUi();
                }
            }
        ));
        panel.Children().Append(Scroll(actions, true));
        for (const auto* key : {"UseTwinSimulation", "UseImageSequence", "RequireRobotFeedback"})
        {
            runControls_.push_back(featureChecks_.at(key));
        }
        runControls_.push_back(featureText_.at("SequenceDirectory"));
        for (const auto* key : {"StableFrames", "FeedbackTimeout", "CompletionTimeout"})
        {
            runControls_.push_back(featureNumbers_.at(key));
        }
        return panel;
    }

    FrameworkElement MainWindow::BuildAutomation()
    {
        auto panel = Panel();
        panel.Children().Append(Text(L"自动识别与联动", 28));
        panel.Children().Append(
            Text(L"单工位逐件处理：稳定空场 → 到料 → 稳定识别 → 唯一提交 → 等待离场。")
        );
        auto editor = Panel();
        ComboBox engine;
        engine.Header(winrt::box_value(L"自动识别引擎"));
        for (const auto* value : {L"轮廓面积 / 周长", L"YOLO 类别识别", L"YOLO ＋ 轮廓复核"})
        {
            engine.Items().Append(winrt::box_value(value));
        }
        engine.SelectedIndex(0);
        engine.MinWidth(300);
        featureChoices_.emplace("Engine", engine);
        editor.Children().Append(engine);
        auto model = Panel();
        model.Children().Append(Text(L"自动识别模型", 18));
        BuildModelFields(model, "automatic");
        model.Children().Append(Command(
            L"复制手动 YOLO 参数",
            [this]
            {
                const auto current = ReadModelFields("automatic");
                if (current.at("ModelPath") != manualYolo_.at("ModelPath")
                    || current.at("LabelsPath") != manualYolo_.at("LabelsPath")
                    || current.at("Task") != manualYolo_.at("Task"))
                {
                    automaticYoloDraft_["Mappings"] = Json::array();
                }
                syncingFeatures_ = true;
                automaticYoloDraft_["Model"] = manualYolo_;
                LoadModelFields("automatic", manualYolo_);
                syncingFeatures_ = false;
                RefreshMappings();
            }
        ));
        auto detection = Panel();
        detection.Children().Append(Text(L"识别区域与轨迹", 18));
        auto timing = Panel(true);
        FeatureNumber(timing, "InferenceHz", L"推理频率 Hz", .1, 20, 5, .1).Width(118);
        FeatureNumber(timing, "TrackIou", L"轨迹关联 IoU", .0001, 1, .3, .05).Width(118);
        FeatureNumber(timing, "MissingFrames", L"漏检保留帧数", 0, 20, 2).Width(118);
        detection.Children().Append(Scroll(timing, true));
        auto roi = Panel(true);
        FeatureNumber(roi, "RoiX", L"ROI X", 0, 1, 0, .05).Width(105);
        FeatureNumber(roi, "RoiY", L"ROI Y", 0, 1, 0, .05).Width(105);
        FeatureNumber(roi, "RoiWidth", L"ROI 宽", .0001, 1, 1, .05).Width(105);
        FeatureNumber(roi, "RoiHeight", L"ROI 高", .0001, 1, 1, .05).Width(105);
        detection.Children().Append(Scroll(roi, true));
        auto mappings = Panel();
        mappings.Children().Append(Text(L"类别到产品映射", 18));
        mappings.Children().Append(Text(L"类别编号从 0 开始，产品来自当前产品库。", 13));
        auto mapping = Panel(true);
        FeatureNumber(mapping, "MappingClass", L"类别编号", 0, 65535, 0).Width(118);
        ComboBox product;
        product.Header(winrt::box_value(L"产品"));
        product.Width(240);
        featureChoices_.emplace("MappingProduct", product);
        mapping.Children().Append(product);
        auto mappingActions = Panel(true);
        mappingActions.Children().Append(Command(
            L"添加 / 更新映射",
            [this]
            {
                const auto index = featureChoices_.at("MappingProduct").SelectedIndex();
                if (index < 0 || static_cast<std::size_t>(index) >= products_.size())
                {
                    throw std::invalid_argument("请先选择当前产品库中的产品");
                }
                const int classId = Integer(featureNumbers_.at("MappingClass"));
                auto mappings = automaticYoloDraft_.at("Mappings");
                Json updated = Json::array();
                for (const auto& entry : mappings)
                {
                    if (entry.at("ClassId").get<int>() != classId)
                    {
                        updated.push_back(entry);
                    }
                }
                updated.push_back({{"ClassId", classId}, {"ProductId", products_[index].id}});
                automaticYoloDraft_["Mappings"] = updated;
                RefreshMappings();
            }
        ));
        mappingActions.Children().Append(Command(
            L"移除映射",
            [this]
            {
                const int index = mappingView_.SelectedIndex();
                if (index >= 0
                    && static_cast<std::size_t>(index) < automaticYoloDraft_.at("Mappings").size())
                {
                    automaticYoloDraft_["Mappings"].erase(index);
                    RefreshMappings();
                }
            }
        ));
        mappings.Children().Append(Scroll(mapping, true));
        mappings.Children().Append(Scroll(mappingActions, true));
        mappingView_.MaxHeight(220);
        mappings.Children().Append(mappingView_);
        auto actions = Panel(true);
        actions.Children().Append(Command(
            L"应用自动配置",
            [this]
            {
                ApplyAutomation();
            },
            true,
            CommandAppearance::Primary
        ));
        actions.Children().Append(Command(
            L"撤销自动配置",
            [this]
            {
                LoadFeatureSettings();
            }
        ));
        panel.Children().Append(Scroll(actions, true));
        auto tuning = Panel();
        tuning.Children().Append(Card(detection));
        tuning.Children().Append(Card(mappings));
        editor.Children().Append(ResponsivePair(
            Card(model), tuning, 1040, {1, GridUnitType::Star}, {1, GridUnitType::Star}
        ));
        ContentControl control;
        control.Content(editor);
        control.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        featureEditors_.push_back(control);

        Grid page;
        page.RowSpacing(12);
        RowDefinition header;
        header.Height(GridLengthHelper::Auto());
        page.RowDefinitions().Append(header);
        page.RowDefinitions().Append(RowDefinition());
        page.Children().Append(panel);
        auto form = Scroll(control);
        Grid::SetRow(form, 1);
        page.Children().Append(form);
        return page;
    }

    FrameworkElement MainWindow::BuildContinuous()
    {
        auto panel = Panel();
        panel.Margin({9, 6, 0, 0});
        panel.Children().Append(Text(L"区域内目标与轨迹", 18));
        panel.Children().Append(Text(L"当前目标的轨迹编号仅在本次运行有效，业务件编号独立记录。"));
        continuousResults_.MaxHeight(360);
        panel.Children().Append(continuousResults_);
        lastMessage_.IsReadOnly(true);
        lastMessage_.AcceptsReturn(true);
        lastMessage_.TextWrapping(TextWrapping::Wrap);
        lastMessage_.Header(winrt::box_value(L"最近提交报文"));
        lastMessage_.MaxHeight(180);
        panel.Children().Append(lastMessage_);
        return Scroll(panel);
    }

    FrameworkElement MainWindow::BuildHistory()
    {
        auto panel = Panel();
        panel.Children().Append(Text(L"运行追溯与统计", 28));
        panel.Children().Append(
            Text(L"按件编号统计；发送成功与执行完成分别记录。查询不占用相机或执行端。")
        );
        auto filters = Panel();
        auto dateFrom = Panel();
        FeatureText(dateFrom, "HistoryFrom", L"起始日期（YYYY-MM-DD）").Text(DateText(7));
        auto dateUntil = Panel();
        FeatureText(dateUntil, "HistoryUntil", L"结束日期（含当天）").Text(DateText(0));
        auto product = Panel();
        FeatureText(product, "HistoryProduct", L"产品名称包含");
        auto endpoint = Panel();
        FeatureText(endpoint, "HistoryEndpoint", L"执行端包含");
        const GridLength fieldWidth{1, GridUnitType::Star};
        auto dates = ResponsivePair(dateFrom, dateUntil, 400, fieldWidth, fieldWidth);
        auto keywords = ResponsivePair(product, endpoint, 400, fieldWidth, fieldWidth);
        filters.Children().Append(ResponsivePair(dates, keywords, 840, fieldWidth, fieldWidth));
        auto choices = Panel(true);
        ComboBox outcome;
        outcome.Header(winrt::box_value(L"结果"));
        for (const auto* name : {L"全部", L"待识别 / 待确认", L"已发送", L"完成", L"异常", L"未知"})
        {
            outcome.Items().Append(winrt::box_value(name));
        }
        outcome.SelectedIndex(0);
        featureChoices_.emplace("HistoryOutcome", outcome);
        choices.Children().Append(outcome);
        choices.Children().Append(Command(
            L"查询 / 刷新",
            [this]
            {
                QueryRunHistory();
            },
            false,
            CommandAppearance::Primary
        ));
        choices.Children().Append(Command(
            L"选择日志目录",
            [this]
            {
                const auto path = PickFolder();
                if (!path.empty())
                {
                    historyDirectory_ = path;
                    QueryRunHistory();
                }
            },
            false
        ));
        choices.Children().Append(Command(
            L"查看 WPF 历史",
            [this]
            {
                historyDirectory_ = ApplicationData().parent_path()
                                    / L"DigitalTwinIndustrialAutomationPlatform.NativeWpf/run-logs";
                QueryRunHistory();
            },
            false
        ));
        choices.Children().Append(Command(
            L"本应用历史",
            [this]
            {
                historyDirectory_ = dataDirectory_ / L"run-logs";
                QueryRunHistory();
            },
            false
        ));
        filters.Children().Append(Scroll(choices, true));
        panel.Children().Append(Card(filters));
        historySummary_.FontSize(13);
        historySummary_.TextWrapping(TextWrapping::Wrap);
        panel.Children().Append(historySummary_);
        auto paging = Panel(true);
        paging.Children().Append(Command(
            L"上一页",
            [this]
            {
                ShowHistoryPage(-1);
            },
            false
        ));
        paging.Children().Append(Command(
            L"下一页",
            [this]
            {
                ShowHistoryPage(1);
            },
            false
        ));
        paging.Children().Append(Command(
            L"导出全部查询 CSV",
            [this]
            {
                ExportHistory(false);
            },
            false
        ));
        paging.Children().Append(Command(
            L"导出选中件证据 ZIP",
            [this]
            {
                ExportHistory(true);
            },
            false
        ));
        auto records = Panel();
        records.Children().Append(Text(L"运行记录", 18));
        records.Children().Append(Scroll(paging, true));
        historyView_.Height(120);
        historyView_.SelectionChanged(
            [this](const auto&, const auto&)
            {
                ShowHistoryItem();
            }
        );
        records.Children().Append(historyView_);
        auto evidence = Panel();
        evidence.Children().Append(Text(L"逐件证据", 18));
        evidence.Children().Append(historyItemTitle_);
        historyItemTitle_.Text(L"选择一条记录查看原图、标注图和参数快照。");
        historyItemTitle_.FontSize(13);
        historyItemTitle_.TextWrapping(TextWrapping::Wrap);
        const auto picture = [](const wchar_t* title, const Image& image)
        {
            auto photo = Panel();
            photo.Spacing(4);
            photo.Children().Append(Text(title, 12));
            image.Height(140);
            image.Stretch(Stretch::Uniform);
            auto background = Card(image);
            background.Padding({4, 4, 4, 4});
            photo.Children().Append(background);
            return photo;
        };
        evidence.Children().Append(ResponsivePair(
            picture(L"原图", historyOriginal_),
            picture(L"标注图", historyAnnotated_),
            260,
            fieldWidth,
            fieldWidth
        ));
        historyDetails_.IsReadOnly(true);
        historyDetails_.AcceptsReturn(true);
        historyDetails_.TextWrapping(TextWrapping::Wrap);
        historyDetails_.MaxHeight(300);
        Expander parameters;
        parameters.Header(winrt::box_value(L"逐件详情与参数快照"));
        parameters.HorizontalAlignment(HorizontalAlignment::Stretch);
        parameters.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        parameters.Content(historyDetails_);
        evidence.Children().Append(parameters);
        auto recordCard = Card(records);
        recordCard.VerticalAlignment(VerticalAlignment::Top);
        panel.Children().Append(ResponsivePair(
            recordCard, Card(evidence), 960, {3, GridUnitType::Star}, {2, GridUnitType::Star}
        ));
        auto policy = Panel();
        FeatureCheck(policy, "SaveImages", L"保存逐件原图 / 标注图");
        auto limits = Panel(true);
        FeatureNumber(limits, "RetentionDays", L"图片保留天数", 1, 3650, 30);
        FeatureNumber(limits, "ImageLimitMb", L"图片容量上限 MB", 1, 102400, 512);
        limits.Children().Append(Command(
            L"保存图片留存设置",
            [this]
            {
                SaveHistoryPolicy();
            },
            false
        ));
        policy.Children().Append(Scroll(limits, true));
        policy.Children().Append(
            Text(L"设置从下一次自动运行生效，仅清理追溯 PNG；业务记录和参数快照保留。")
        );
        Expander retention;
        retention.Header(winrt::box_value(L"图片留存设置"));
        retention.HorizontalAlignment(HorizontalAlignment::Stretch);
        retention.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        retention.Content(policy);
        panel.Children().Append(retention);
        return Scroll(panel);
    }

    void MainWindow::NavigateFeature(const std::wstring& key)
    {
        for (const auto& entry : navigation_.MenuItems())
        {
            const auto item = entry.try_as<NavigationViewItem>();
            if (item && winrt::unbox_value<winrt::hstring>(item.Tag()) == key)
            {
                navigation_.SelectedItem(item);
                return;
            }
        }
    }

    void MainWindow::LoadFeatureSettings()
    {
        syncingFeatures_ = true;
        LoadModelFields("manual", manualYolo_);
        automaticYoloDraft_ = preferences_.yolo;
        LoadModelFields("automatic", automaticYoloDraft_.at("Model"));
        featureChoices_.at("Engine").SelectedIndex(
            preferences_.engine == "Yolo"              ? 1
            : preferences_.engine == "YoloWithContour" ? 2
                                                       : 0
        );
        for (const auto* key :
             {"InferenceHz", "TrackIou", "MissingFrames", "RoiX", "RoiY", "RoiWidth", "RoiHeight"})
        {
            featureNumbers_.at(key).Value(automaticYoloDraft_.at(key).get<double>());
        }
        featureChecks_.at("UseTwinSimulation").IsChecked(preferences_.useTwinSimulation);
        featureChecks_.at("UseImageSequence").IsChecked(preferences_.useImageSequence);
        featureChecks_.at("RequireRobotFeedback").IsChecked(preferences_.requireRobotFeedback);
        featureChecks_.at("TelemetryEnabled").IsChecked(preferences_.telemetryEnabled);
        featureText_.at("SequenceDirectory").Text(preferences_.imageSequenceDirectory.wstring());
        featureNumbers_.at("StableFrames").Value(preferences_.stableFrames);
        featureNumbers_.at("FeedbackTimeout").Value(preferences_.feedbackTimeout);
        featureNumbers_.at("CompletionTimeout").Value(preferences_.completionTimeout);
        auto policy = DefaultHistorySettings();
        const auto path = dataDirectory_ / L"run-logs/history-settings.json";
        if (fs::is_regular_file(path))
        {
            try
            {
                policy.update(Json::parse(ReadText(path)));
                ValidateHistorySettings(policy);
            }
            catch (...)
            {
                policy = DefaultHistorySettings();
            }
        }
        featureChecks_.at("SaveImages").IsChecked(policy.at("SaveImages").get<bool>());
        featureNumbers_.at("RetentionDays").Value(policy.at("RetentionDays").get<double>());
        featureNumbers_.at("ImageLimitMb").Value(policy.at("ImageLimitMb").get<double>());
        syncingFeatures_ = false;
        RefreshFeatureProducts();
        RefreshMappings();
    }

    void MainWindow::RefreshFeatureProducts()
    {
        if (!featureChoices_.contains("MappingProduct"))
        {
            return;
        }
        auto choice = featureChoices_.at("MappingProduct");
        choice.Items().Clear();
        for (const auto& product : products_)
        {
            choice.Items().Append(winrt::box_value(Wide(product.name)));
        }
        choice.SelectedIndex(products_.empty() ? -1 : 0);
        RefreshMappings();
        if (telemetry_)
        {
            telemetry_->SetSession(automatic_, products_);
        }
    }

    void MainWindow::RefreshMappings()
    {
        mappingView_.Items().Clear();
        for (const auto& mapping : automaticYoloDraft_.at("Mappings"))
        {
            const auto id = mapping.at("ProductId").get<std::string>();
            const auto product = std::find_if(
                products_.begin(),
                products_.end(),
                [&](const auto& entry)
                {
                    return entry.id == id;
                }
            );
            auto label = Text(
                L"类别 " + std::to_wstring(mapping.at("ClassId").get<int>()) + L" → "
                    + (product == products_.end() ? L"产品已移出库" : Wide(product->name)),
                13
            );
            ToolTipService::SetToolTip(label, winrt::box_value(Wide(id)));
            mappingView_.Items().Append(label);
        }
    }

    void MainWindow::ApplyYolo()
    {
        const auto settings = ReadModelFields("manual");
        ValidateYoloModel(settings);
        RunBackground(
            L"正在保存 YOLO 参数……",
            [this, settings]
            {
                AtomicWrite(dataDirectory_ / L"yolo.json", settings.dump(2));
            },
            [this, settings]
            {
                manualYolo_ = settings;
                status_.Text(L"YOLO 参数已保存，自动识别参数保持独立。");
            }
        );
    }

    void MainWindow::RunYolo()
    {
        RunYolo(manualYolo_);
    }

    void MainWindow::RunYolo(const Json& model)
    {
        if (!CanProcess())
        {
            return;
        }
        const auto image = source_;
        const auto sourceName = sourceName_;
        auto result = std::make_shared<YoloResult>();
        RunBackground(
            L"正在执行 YOLO 原生推理……",
            [=]
            {
                YoloSession session(model);
                *result = session.Predict(image);
            },
            [this, result, model, sourceName]
            {
                InvalidateTraining();
                operation_ = Operation::Original;
                lastYoloReport_ = result->report;
                lastYoloSettings_ = model;
                lastYoloSource_ = sourceName;
                ShowImage(result->image);
                yoloResults_.Items().Clear();
                for (const auto& detection : result->report.at("Detections"))
                {
                    yoloResults_.Items().Append(Text(DetectionText(detection), 13));
                }
                status_.Text(
                    L"YOLO · " + Wide(result->report.at("Task").get<std::string>()) + L" · "
                    + std::to_wstring(result->report.at("Detections").size())
                    + L" 项结果，可查看或导出 JSON。"
                );
            }
        );
    }

    void MainWindow::ExportYolo()
    {
        if (lastYoloReport_.is_null())
        {
            status_.Text(L"请先对当前图像运行 YOLO 识别。");
            return;
        }
        const auto path = PickSave(L"*.json", L"json", L"yolo-results.json");
        if (path.empty())
        {
            return;
        }
        Json result = {
            {"Source", Utf8(lastYoloSource_)},
            {"Model", lastYoloSettings_.at("ModelPath")},
            {"InputSize", lastYoloSettings_.at("InputSize")},
            {"Confidence", lastYoloSettings_.at("Confidence")},
            {"Iou", lastYoloSettings_.at("Iou")},
            {"Result", lastYoloReport_}
        };
        RunBackground(
            L"正在导出 YOLO JSON……",
            [=]
            {
                AtomicWrite(path, result.dump(2));
            }
        );
    }

    void MainWindow::ApplyAutomation()
    {
        auto settings = ReadAutomationFields();
        const int engine = featureChoices_.at("Engine").SelectedIndex();
        settings.engine = engine == 1 ? "Yolo" : engine == 2 ? "YoloWithContour" : "Contour";
        settings.yolo = automaticYoloDraft_;
        settings.yolo["Model"] = ReadModelFields("automatic");
        for (const auto* key : {"InferenceHz", "TrackIou", "RoiX", "RoiY", "RoiWidth", "RoiHeight"})
        {
            settings.yolo[key] = featureNumbers_.at(key).Value();
        }
        settings.yolo["MissingFrames"] = Integer(featureNumbers_.at("MissingFrames"));
        settings.ValidateAutomation(false);
        const auto products = products_;
        auto completed = std::make_shared<Preferences>(settings);
        RunBackground(
            L"正在验证并保存自动识别配置……",
            [this, completed, products]
            {
                if (completed->engine != "Contour")
                {
                    ValidateYoloAutomation(*completed, products);
                    const auto model = completed->yolo.at("Model");
                    completed->yolo["ExpectedModelSha256"] = Sha256(ReadText(
                        Wide(model.at("ModelPath").get<std::string>()), 512ULL * 1024 * 1024
                    ));
                    const auto labels = model.value("LabelsPath", std::string());
                    completed->yolo["ExpectedLabelsSha256"] =
                        Sha256(labels.empty() ? std::string() : ReadText(Wide(labels)));
                }
                completed->Save(dataDirectory_);
            },
            [this, completed]
            {
                preferences_ = *completed;
                automaticYoloDraft_ = preferences_.yolo;
                status_.Text(L"自动配置已应用；运行时将核对模型与类别表指纹。");
            }
        );
    }

    void MainWindow::QueryRunHistory()
    {
        if (busy_ || closing_)
        {
            return;
        }
        HistoryQuery query;
        query.from = winrt::to_string(featureText_.at("HistoryFrom").Text());
        query.until = winrt::to_string(featureText_.at("HistoryUntil").Text());
        query.product = winrt::to_string(featureText_.at("HistoryProduct").Text());
        query.endpoint = winrt::to_string(featureText_.at("HistoryEndpoint").Text());
        const int choice = featureChoices_.at("HistoryOutcome").SelectedIndex();
        const std::vector<std::string> outcomes = {
            "", "Observing", "Sent", "Completed", "Failed", "Unknown"
        };
        query.outcome = outcomes.at(std::max(0, choice));
        if (historyDirectory_.empty())
        {
            historyDirectory_ = dataDirectory_ / L"run-logs";
        }
        const auto directory = historyDirectory_;
        auto result = std::make_shared<HistoryResult>();
        RunBackground(
            L"正在读取运行历史快照……",
            [this, directory, query, result]
            {
                *result = QueryHistory(directory, query, actionCancellation_.get_token());
            },
            [this, result]
            {
                historyResult_ = std::move(*result);
                historyPage_ = 0;
                ShowHistoryPage();
                status_.Text(
                    L"查询完成，警告 " + std::to_wstring(historyResult_.warnings.size()) + L" 项。"
                );
            }
        );
    }

    void MainWindow::ShowHistoryPage(int delta)
    {
        if (busy_ || closing_)
        {
            return;
        }
        if (delta < 0 && historyPage_ > 0)
        {
            --historyPage_;
        }
        if (delta > 0 && (historyPage_ + 1) * 200 < historyResult_.items.size())
        {
            ++historyPage_;
        }
        historyView_.Items().Clear();
        const auto begin = historyPage_ * 200;
        const auto end = std::min(begin + 200, historyResult_.items.size());
        historyView_.Height(std::clamp(static_cast<double>(end - begin) * 56, 96.0, 270.0));
        for (auto index = begin; index < end; ++index)
        {
            const auto& item = historyResult_.items[index];
            historyView_.Items().Append(Text(
                Wide(item.at("Time").get<std::string>()) + L" · "
                    + Wide(item.value("Product", "未确定")) + L" · " + OutcomeTitle(item) + L"\n"
                    + Wide(item.value("State", "")),
                13
            ));
        }
        const auto& summary = historyResult_.summary;
        std::wstring statistics;
        if (!summary.is_null())
        {
            statistics =
                L"到料 " + std::to_wstring(summary.at("Items").get<int>()) + L" 件 · 稳定识别 "
                + std::to_wstring(summary.at("Recognized").get<int>()) + L" 件 · 已发送 "
                + std::to_wstring(summary.at("Sent").get<int>()) + L" 件 · 确认完成 "
                + std::to_wstring(summary.at("Completed").get<int>()) + L" 件（沙盘仿真 "
                + std::to_wstring(summary.at("SimulationCompleted").get<int>()) + L" 件）\n异常 "
                + std::to_wstring(summary.at("Failed").get<int>()) + L" · 超时 "
                + std::to_wstring(summary.at("TimedOut").get<int>()) + L" · 未知 / 待确认 "
                + std::to_wstring(summary.at("Unknown").get<int>()) + L" · 旧版采样 "
                + std::to_wstring(summary.at("LegacySamples").get<int>()) + L" 次 · 识别率 "
                + std::to_wstring(summary.at("RecognitionPercent").get<double>()) + L"% · 平均耗时 "
                + std::to_wstring(summary.at("AverageElapsedMs").get<double>()) + L" ms";
        }
        historySummary_.Text(
            L"第 " + std::to_wstring(historyPage_ + 1) + L" 页 / "
            + std::to_wstring(std::max<std::size_t>(1, (historyResult_.items.size() + 199) / 200))
            + L" 页 · " + std::to_wstring(historyResult_.items.size()) + L" 条\n" + statistics
            + L"\n" + historyDirectory_.wstring()
        );
    }

    void MainWindow::ShowHistoryItem()
    {
        const int index = historyView_.SelectedIndex();
        const auto absolute = historyPage_ * 200 + static_cast<std::size_t>(std::max(0, index));
        if (busy_ || closing_)
        {
            return;
        }
        historyOriginal_.Source(nullptr);
        historyAnnotated_.Source(nullptr);
        historyDetails_.Text(L"");
        if (index < 0 || absolute >= historyResult_.items.size())
        {
            historyItemTitle_.Text(L"选择一条记录查看原图、标注图和参数快照。");
            return;
        }
        const auto item = historyResult_.items[absolute];
        historyItemTitle_.Text(Wide(item.value("Product", "未确定")) + L" · " + OutcomeTitle(item));
        auto text = std::make_shared<std::string>();
        auto images = std::make_shared<std::vector<cv::Mat>>(2);
        RunBackground(
            L"正在读取逐件证据……",
            [=]
            {
                *text = item.dump(2) + "\n\n" + ReadHistoryContext(item);
                int imageIndex = 0;
                for (const auto* key : {"OriginalImage", "AnnotatedImage"})
                {
                    const auto path = EvidencePath(
                        item,
                        item.contains(key) && item.at(key).is_string()
                            ? item.at(key).get<std::string>()
                            : ""
                    );
                    if (!path.empty())
                    {
                        images->at(imageIndex) = ReadImage(path);
                    }
                    ++imageIndex;
                }
            },
            [this, text, images]
            {
                historyDetails_.Text(Wide(*text));
                if (!images->at(0).empty())
                {
                    historyOriginal_.Source(Preview(images->at(0)));
                }
                if (!images->at(1).empty())
                {
                    historyAnnotated_.Source(Preview(images->at(1)));
                }
            }
        );
    }

    void MainWindow::ExportHistory(bool zip)
    {
        if (busy_ || closing_)
        {
            return;
        }
        Json item;
        if (zip)
        {
            const int index = historyView_.SelectedIndex();
            if (index < 0)
            {
                return;
            }
            item = historyResult_.items.at(historyPage_ * 200 + index);
        }
        const auto path = PickSave(
            zip ? L"*.zip" : L"*.csv",
            zip ? L"zip" : L"csv",
            zip ? L"逐件证据.zip" : L"历史查询.csv"
        );
        if (path.empty())
        {
            return;
        }
        const auto rows = historyResult_.items;
        RunBackground(
            L"正在导出历史证据……",
            [=]
            {
                if (zip)
                {
                    ExportEvidenceZip(path, item);
                }
                else
                {
                    ExportHistoryCsv(path, rows);
                }
            }
        );
    }

    void MainWindow::SaveHistoryPolicy()
    {
        const Json settings = {
            {"SaveImages", featureChecks_.at("SaveImages").IsChecked().Value()},
            {"RetentionDays", Integer(featureNumbers_.at("RetentionDays"))},
            {"ImageLimitMb", Integer(featureNumbers_.at("ImageLimitMb"))}
        };
        ValidateHistorySettings(settings);
        RunBackground(
            L"正在保存图片留存设置……",
            [this, settings]
            {
                AtomicWrite(dataDirectory_ / L"run-logs/history-settings.json", settings.dump(2));
            }
        );
    }
}
