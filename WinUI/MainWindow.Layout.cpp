#include "MainWindow.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace DigitalTwin::UI
{
    namespace
    {
        AcrylicBrush Glass(double tintOpacity = .28)
        {
            AcrylicBrush brush;
            brush.TintColor({255, 246, 250, 255});
            brush.TintOpacity(tintOpacity);
            brush.TintLuminosityOpacity(.76);
            brush.FallbackColor({255, 238, 244, 250});
            return brush;
        }

        LinearGradientBrush Gradient(winrt::Windows::UI::Color start, winrt::Windows::UI::Color end)
        {
            LinearGradientBrush brush;
            brush.StartPoint({0, 0});
            brush.EndPoint({1, 1});
            GradientStop first;
            first.Color(start);
            first.Offset(0);
            GradientStop last;
            last.Color(end);
            last.Offset(1);
            brush.GradientStops().Append(first);
            brush.GradientStops().Append(last);
            return brush;
        }

        ResourceDictionary GlassResources()
        {
            // 使用 WinUI 原有控件模板，保留键盘焦点、悬停、按下和禁用状态。
            return Markup::XamlReader::Load(LR"glass(
<ResourceDictionary
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    <Color x:Key="SystemAccentColor">#397DCE</Color>
    <SolidColorBrush x:Key="SystemControlHighlightAccentBrush" Color="#397DCE" />
    <SolidColorBrush x:Key="AccentFillColorDefaultBrush" Color="#397DCE" />
    <SolidColorBrush x:Key="ButtonBackground" Color="#AFFFFFFF" />
    <SolidColorBrush x:Key="ButtonBackgroundPointerOver" Color="#F2FFFFFF" />
    <SolidColorBrush x:Key="ButtonBackgroundPressed" Color="#D4E5F5" />
    <SolidColorBrush x:Key="ButtonBackgroundDisabled" Color="#50FFFFFF" />
    <SolidColorBrush x:Key="ButtonBorderBrush" Color="#BFFFFFFF" />
    <SolidColorBrush x:Key="ButtonBorderBrushPointerOver" Color="#FFFFFFFF" />
    <SolidColorBrush x:Key="ButtonBorderBrushPressed" Color="#80A6C7E4" />
    <SolidColorBrush x:Key="ButtonBorderBrushDisabled" Color="#30FFFFFF" />
    <SolidColorBrush x:Key="ButtonForeground" Color="#2A4059" />
    <SolidColorBrush x:Key="ButtonForegroundPointerOver" Color="#1C4C7A" />
    <SolidColorBrush x:Key="ButtonForegroundPressed" Color="#1C4C7A" />
    <SolidColorBrush x:Key="ButtonForegroundDisabled" Color="#73869D" />
    <SolidColorBrush x:Key="TextControlBackground" Color="#7FFFFFFF" />
    <SolidColorBrush x:Key="TextControlBackgroundPointerOver" Color="#BFFFFFFF" />
    <SolidColorBrush x:Key="TextControlBackgroundFocused" Color="#EFFFFFFF" />
    <SolidColorBrush x:Key="TextControlBorderBrush" Color="#65A8BED3" />
    <SolidColorBrush x:Key="TextControlBorderBrushPointerOver" Color="#99A2BCD5" />
    <SolidColorBrush x:Key="TextControlBorderBrushFocused" Color="#397DCE" />
    <SolidColorBrush x:Key="TextControlForeground" Color="#2A4059" />
    <SolidColorBrush x:Key="ComboBoxBackground" Color="#80FFFFFF" />
    <SolidColorBrush x:Key="ComboBoxBackgroundPointerOver" Color="#CFFFFFFF" />
    <SolidColorBrush x:Key="ComboBoxBorderBrush" Color="#65A8BED3" />
    <SolidColorBrush x:Key="NavigationViewContentBackground" Color="Transparent" />
    <SolidColorBrush x:Key="NavigationViewExpandedPaneBackground" Color="#28FFFFFF" />
    <SolidColorBrush x:Key="NavigationViewDefaultPaneBackground" Color="#BFE9F1FA" />
    <SolidColorBrush x:Key="NavigationViewItemBackgroundSelected" Color="#70FFFFFF" />
    <SolidColorBrush x:Key="NavigationViewItemBackgroundSelectedPointerOver" Color="#B0FFFFFF" />
    <SolidColorBrush x:Key="TabViewBackground" Color="Transparent" />
    <SolidColorBrush x:Key="TabViewItemHeaderBackground" Color="Transparent" />
    <SolidColorBrush x:Key="TabViewItemHeaderBackgroundSelected" Color="#AFFFFFFF" />
    <SolidColorBrush x:Key="TabViewItemHeaderBackgroundPointerOver" Color="#65FFFFFF" />
    <SolidColorBrush x:Key="TabViewItemHeaderForeground" Color="#64788F" />
    <SolidColorBrush x:Key="TabViewItemHeaderForegroundSelected" Color="#285B89" />
    <SolidColorBrush x:Key="TabViewItemHeaderBorderBrush" Color="Transparent" />
    <SolidColorBrush x:Key="TabViewItemHeaderBorderBrushSelected" Color="#80FFFFFF" />
    <CornerRadius x:Key="ControlCornerRadius">9</CornerRadius>
    <CornerRadius x:Key="OverlayCornerRadius">14</CornerRadius>
    <Style x:Key="GlassButtonStyle" TargetType="Button">
        <Setter Property="Height" Value="36" />
        <Setter Property="MinWidth" Value="76" />
        <Setter Property="Padding" Value="13,0" />
        <Setter Property="FontSize" Value="13" />
        <Setter Property="CornerRadius" Value="10" />
        <Setter Property="BorderThickness" Value="1" />
        <Setter Property="Background" Value="{StaticResource ButtonBackground}" />
        <Setter Property="BorderBrush" Value="{StaticResource ButtonBorderBrush}" />
        <Setter Property="Foreground" Value="{StaticResource ButtonForeground}" />
        <Setter Property="VerticalAlignment" Value="Bottom" />
    </Style>
    <Style x:Key="GlassToolButtonStyle" TargetType="Button" BasedOn="{StaticResource GlassButtonStyle}">
        <Setter Property="Height" Value="32" />
        <Setter Property="MinWidth" Value="54" />
        <Setter Property="Padding" Value="11,0" />
        <Setter Property="CornerRadius" Value="8" />
        <Setter Property="Background" Value="#40FFFFFF" />
        <Setter Property="BorderBrush" Value="Transparent" />
    </Style>
    <DataTemplate x:Key="WorkspaceLabel">
        <TextBlock Text="{Binding}" FontSize="14" FontWeight="Normal" />
    </DataTemplate>
</ResourceDictionary>
)glass")
                .as<ResourceDictionary>();
        }
    }

    TextBlock MainWindow::Text(const std::wstring& value, double size)
    {
        TextBlock text;
        text.Text(value);
        text.FontSize(size);
        text.TextWrapping(TextWrapping::Wrap);
        text.Foreground(SolidColorBrush({255, 38, 58, 82}));
        if (size >= 24)
        {
            text.FontWeight({600});
        }
        return text;
    }

    StackPanel MainWindow::Panel(bool horizontal)
    {
        StackPanel panel;
        panel.Spacing(horizontal ? 8 : 12);
        if (horizontal)
        {
            panel.Orientation(Orientation::Horizontal);
        }
        return panel;
    }

    ScrollViewer MainWindow::Scroll(const UIElement& content, bool horizontal)
    {
        ScrollViewer scroll;
        scroll.Content(content);
        scroll.HorizontalScrollBarVisibility(
            horizontal ? ScrollBarVisibility::Auto : ScrollBarVisibility::Disabled
        );
        scroll.VerticalScrollBarVisibility(
            horizontal ? ScrollBarVisibility::Disabled : ScrollBarVisibility::Auto
        );
        scroll.HorizontalScrollMode(horizontal ? ScrollMode::Enabled : ScrollMode::Disabled);
        scroll.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        return scroll;
    }

    Border MainWindow::Card(const UIElement& content)
    {
        Border border;
        border.Padding({16, 16, 16, 16});
        border.CornerRadius({18, 18, 18, 18});
        border.Background(Glass());
        border.BorderBrush(Gradient({245, 255, 255, 255}, {95, 178, 201, 224}));
        border.BorderThickness({1, 1, 1, 1});
        border.Shadow(ThemeShadow());
        border.Translation({0, 0, 8});
        border.Child(content);
        return border;
    }

    Grid MainWindow::ResponsivePair(
        const FrameworkElement& first,
        const FrameworkElement& second,
        double stackBelow,
        GridLength firstWidth,
        GridLength secondWidth,
        bool fillHeight
    )
    {
        Grid grid;
        ColumnDefinition lead;
        ColumnDefinition trailing;
        RowDefinition top;
        RowDefinition bottom;
        grid.ColumnDefinitions().Append(lead);
        grid.ColumnDefinitions().Append(trailing);
        grid.RowDefinitions().Append(top);
        grid.RowDefinitions().Append(bottom);
        grid.Children().Append(first);
        grid.Children().Append(second);

        // 只移动现有控件，切换布局时保留选中项、输入值和图像缩放状态。
        const auto arrange = [=](const Grid& panel, bool stacked)
        {
            lead.Width(stacked ? GridLength{1, GridUnitType::Star} : firstWidth);
            trailing.Width(stacked ? GridLength{0, GridUnitType::Pixel} : secondWidth);
            top.Height(fillHeight ? GridLength{3, GridUnitType::Star} : GridLengthHelper::Auto());
            GridLength secondHeight{0, GridUnitType::Pixel};
            if (stacked)
            {
                secondHeight =
                    fillHeight ? GridLength{2, GridUnitType::Star} : GridLengthHelper::Auto();
            }
            bottom.Height(secondHeight);
            panel.ColumnSpacing(stacked ? 0 : 12);
            panel.RowSpacing(stacked ? 10 : 0);
            Grid::SetColumn(second, stacked ? 0 : 1);
            Grid::SetRow(second, stacked ? 1 : 0);
        };
        arrange(grid, false);
        grid.SizeChanged(
            [arrange, stackBelow](const IInspectable& sender, const SizeChangedEventArgs& args)
            {
                const bool wasStacked = args.PreviousSize().Width < stackBelow;
                const bool stacked = args.NewSize().Width < stackBelow;
                if (args.PreviousSize().Width == 0 || wasStacked != stacked)
                {
                    arrange(sender.as<Grid>(), stacked);
                }
            }
        );
        return grid;
    }

    Button MainWindow::SettingsButton(const wchar_t* title, const UIElement& content, double width)
    {
        Button button;
        button.Style(root_.Resources().Lookup(winrt::box_value(L"GlassButtonStyle")).as<Style>());
        button.Content(winrt::box_value(title));
        auto body = Scroll(content);
        body.Width(width);
        body.MaxHeight(470);
        Flyout flyout;
        flyout.Content(body);
        flyout.Placement(Primitives::FlyoutPlacementMode::BottomEdgeAlignedLeft);
        button.Flyout(flyout);
        return button;
    }

    Button MainWindow::Command(
        const std::wstring& title,
        std::function<void()> action,
        bool staticAction,
        CommandAppearance appearance
    )
    {
        Button button;
        const auto key =
            appearance == CommandAppearance::Tool ? L"GlassToolButtonStyle" : L"GlassButtonStyle";
        button.Style(root_.Resources().Lookup(winrt::box_value(key)).as<Style>());
        button.Content(winrt::box_value(title));
        if (appearance == CommandAppearance::Primary)
        {
            button.Background(Gradient({255, 43, 115, 195}, {255, 42, 91, 164}));
            button.BorderBrush(SolidColorBrush({165, 255, 255, 255}));
            button.Foreground(SolidColorBrush({255, 255, 255, 255}));
            for (const auto* state : {L"ButtonForegroundPointerOver", L"ButtonForegroundPressed"})
            {
                button.Resources().Insert(
                    winrt::box_value(state), SolidColorBrush({255, 255, 255, 255})
                );
            }
            button.Resources().Insert(
                winrt::box_value(L"ButtonBackgroundPointerOver"),
                SolidColorBrush({255, 57, 119, 196})
            );
            button.Resources().Insert(
                winrt::box_value(L"ButtonBackgroundPressed"), SolidColorBrush({255, 44, 95, 160})
            );
        }

        const std::map<std::wstring, std::wstring> glyphs = {
            {L"打开图片", L"\uE8E5"},
            {L"导入文件夹", L"\uE8B7"},
            {L"保存图像", L"\uE74E"},
            {L"扫描相机", L"\uE721"},
            {L"开始预览", L"\uE768"},
            {L"停止预览", L"\uE71A"},
            {L"采样", L"\uE722"},
            {L"连接执行端", L"\uE71B"},
            {L"开始自动识别", L"\uE768"},
            {L"停止识别", L"\uE71A"},
            {L"应用配方", L"\uE73E"},
            {L"进入图像工作区", L"\uE72A"}
        };
        if (const auto found = glyphs.find(title); found != glyphs.end())
        {
            auto content = Panel(true);
            content.VerticalAlignment(VerticalAlignment::Center);
            FontIcon icon;
            icon.FontFamily(FontFamily(L"Segoe MDL2 Assets"));
            icon.FontSize(13);
            icon.Glyph(found->second);
            content.Children().Append(icon);
            TextBlock label;
            label.Text(title);
            label.FontSize(13);
            content.Children().Append(label);
            button.Content(content);
        }
        button.Click(
            [this, action = std::move(action), staticAction](const auto&, const auto&)
            {
                if (closing_ || dialogOpen_ || (staticAction && !CanProcess(false)))
                {
                    return;
                }
                try
                {
                    action();
                }
                catch (const winrt::hresult_error& error)
                {
                    ShowError(winrt::to_string(error.message()));
                }
                catch (const std::exception& error)
                {
                    ShowError(error.what());
                }
            }
        );
        if (staticAction)
        {
            staticControls_.push_back(button);
        }
        return button;
    }

    void MainWindow::BuildLayout()
    {
        root_ = Grid();
        root_.Resources().MergedDictionaries().Append(GlassResources());
        root_.RowDefinitions().Append(RowDefinition());
        RowDefinition bottom;
        bottom.Height(GridLengthHelper::Auto());
        root_.RowDefinitions().Append(bottom);
        // 低饱和渐变让玻璃折射层次在浅色桌面和截图中也能保持清晰。
        root_.Background(Gradient({220, 217, 233, 250}, {210, 223, 242, 236}));

        navigation_ = NavigationView();
        navigation_.IsSettingsVisible(false);
        navigation_.OpenPaneLength(208);
        navigation_.CompactModeThresholdWidth(680);
        navigation_.ExpandedModeThresholdWidth(1150);
        navigation_.PaneTitle(L"数字孪生平台");
        navigation_.Background(SolidColorBrush({0, 255, 255, 255}));
        navigation_.IsBackButtonVisible(NavigationViewBackButtonVisible::Collapsed);
        pageHost_ = Grid();
        pageHost_.Margin({16, 12, 16, 14});
        navigation_.Content(pageHost_);
        for (const auto& entry :
             {std::pair{L"平台首页", L"home"},
              std::pair{L"识别与分拣", L"workspace"},
              std::pair{L"YOLO 识别", L"yolo"},
              std::pair{L"视觉配方", L"settings"},
              std::pair{L"自动识别与联动", L"automation"},
              std::pair{L"运行追溯与统计", L"history"},
              std::pair{L"关于与帮助", L"help"}})
        {
            NavigationViewItem item;
            item.Content(winrt::box_value(entry.first));
            item.Tag(winrt::box_value(entry.second));
            FontIcon icon;
            icon.FontFamily(FontFamily(L"Segoe MDL2 Assets"));
            const std::map<std::wstring, std::wstring> icons = {
                {L"home", L"\uE80F"},
                {L"workspace", L"\uE8A9"},
                {L"settings", L"\uE713"},
                {L"help", L"\uE897"},
                {L"yolo", L"\uE721"},
                {L"automation", L"\uE71B"},
                {L"history", L"\uE81C"}
            };
            icon.Glyph(icons.at(entry.second));
            item.Icon(icon);
            navigation_.MenuItems().Append(item);
        }
        pages_.emplace(L"home", BuildHome());
        pages_.emplace(L"workspace", BuildWorkspace());
        recipePage_ = BuildRecipe();
        pages_.emplace(L"settings", recipePage_);
        pages_.emplace(L"help", BuildHelp());
        pages_.emplace(L"yolo", BuildYolo());
        pages_.emplace(L"automation", BuildAutomation());
        pages_.emplace(L"history", BuildHistory());
        for (const auto& [name, page] : pages_)
        {
            page.Visibility(Visibility::Collapsed);
            pageHost_.Children().Append(page);
        }
        navigation_.SelectionChanged(
            [this](const auto&, const NavigationViewSelectionChangedEventArgs& args)
            {
                if (const auto item = args.SelectedItem().try_as<NavigationViewItem>())
                {
                    Navigate(std::wstring(winrt::unbox_value<winrt::hstring>(item.Tag())));
                }
            }
        );
        root_.Children().Append(navigation_);
        auto footer = Grid();
        footer.Padding({20, 10, 20, 10});
        footer.Background(Glass(.18));
        ColumnDefinition main;
        footer.ColumnDefinitions().Append(main);
        ColumnDefinition state;
        state.Width(GridLengthHelper::Auto());
        footer.ColumnDefinitions().Append(state);
        status_.Text(L"欢迎使用 · 请打开图像或连接相机");
        status_.TextTrimming(TextTrimming::CharacterEllipsis);
        status_.FontSize(12);
        status_.Foreground(SolidColorBrush({255, 79, 105, 132}));
        activity_.FontSize(12);
        activity_.Foreground(SolidColorBrush({255, 56, 110, 160}));
        footer.Children().Append(status_);
        Grid::SetColumn(activity_, 1);
        footer.Children().Append(activity_);
        Grid::SetRow(footer, 1);
        root_.Children().Append(footer);
        NavigateFeature(L"home");
    }

    FrameworkElement MainWindow::BuildHome()
    {
        auto panel = Panel();
        panel.Spacing(16);
        panel.MaxWidth(1120);
        panel.HorizontalAlignment(HorizontalAlignment::Stretch);
        panel.Margin({0, 10, 0, 0});
        panel.Children().Append(Text(L"数字孪生工业自动化平台", 32));

        auto work = Panel();
        work.Children().Append(Text(L"识别与分拣", 24));
        work.Children().Append(Text(L"打开图像或采集相机画面，测量轮廓、保存产品档案并启动分拣。"));
        work.Children().Append(Command(
            L"进入图像工作区",
            [this]
            {
                NavigateFeature(L"workspace");
            },
            false,
            CommandAppearance::Primary
        ));
        panel.Children().Append(Card(work));

        auto vision = Panel();
        vision.Children().Append(Text(L"视觉配置", 20));
        vision.Children().Append(Text(L"调整轮廓配方，或使用 ONNX 模型识别当前图像。"));
        auto visionActions = Panel(true);
        visionActions.Children().Append(Command(
            L"视觉配方",
            [this]
            {
                NavigateFeature(L"settings");
            },
            false
        ));
        visionActions.Children().Append(Command(
            L"YOLO 识别",
            [this]
            {
                NavigateFeature(L"yolo");
            },
            false
        ));
        vision.Children().Append(Scroll(visionActions, true));

        auto execution = Panel();
        execution.Children().Append(Text(L"联动与追溯", 20));
        execution.Children().Append(Text(L"配置自动分拣，查询每件产品的执行结果和图像证据。"));
        auto executionActions = Panel(true);
        executionActions.Children().Append(Command(
            L"自动识别与联动",
            [this]
            {
                NavigateFeature(L"automation");
            },
            false
        ));
        executionActions.Children().Append(Command(
            L"运行追溯",
            [this]
            {
                NavigateFeature(L"history");
            },
            false
        ));
        execution.Children().Append(Scroll(executionActions, true));
        panel.Children().Append(ResponsivePair(
            Card(vision), Card(execution), 620, {1, GridUnitType::Star}, {1, GridUnitType::Star}
        ));
        libraryState_.FontSize(13);
        libraryState_.TextWrapping(TextWrapping::Wrap);
        panel.Children().Append(libraryState_);
        return Scroll(panel);
    }

    FrameworkElement MainWindow::BuildWorkspace()
    {
        Grid page;
        page.RowSpacing(10);
        for (int index = 0; index < 2; ++index)
        {
            RowDefinition row;
            row.Height(GridLengthHelper::Auto());
            page.RowDefinitions().Append(row);
        }
        page.RowDefinitions().Append(RowDefinition());
        auto files = Panel(true);
        files.Children().Append(Command(
            L"打开图片",
            [this]
            {
                ImportImages();
            },
            true,
            CommandAppearance::Primary
        ));
        files.Children().Append(Command(
            L"导入文件夹",
            [this]
            {
                ImportFolder();
            }
        ));
        files.Children().Append(Command(
            L"保存图像",
            [this]
            {
                SaveImage();
            }
        ));
        files.Children().Append(Command(
            L"图像属性",
            [this]
            {
                ShowProperties();
            }
        ));
        auto title = Text(L"识别与分拣", 26);
        title.VerticalAlignment(VerticalAlignment::Center);
        page.Children().Append(ResponsivePair(
            title, Scroll(files, true), 560, GridLengthHelper::Auto(), {1, GridUnitType::Star}
        ));

        auto cameras = Panel(true);
        camerasView_.Width(172);
        camerasView_.PlaceholderText(L"选择相机");
        camerasView_.VerticalAlignment(VerticalAlignment::Bottom);
        cameras.Children().Append(camerasView_);
        cameras.Children().Append(Command(
            L"扫描相机",
            [this]
            {
                DiscoverDevices();
            }
        ));
        startPreview_ = Command(
            L"开始预览",
            [this]
            {
                StartPreview();
            },
            false
        );
        stopPreview_ = Command(
            L"停止预览",
            [this]
            {
                StopDevices();
            },
            false
        );
        sample_ = Command(
            L"采样",
            [this]
            {
                SampleFrame();
            },
            false
        );
        auto cameraActions = Panel(true);
        cameraActions.Children().Append(startPreview_);
        cameraActions.Children().Append(stopPreview_);
        cameraActions.Children().Append(sample_);
        auto cameraOptions = Panel();
        cameraOptions.Children().Append(Text(L"相机分辨率", 16));
        cameraOptions.Children().Append(Text(L"宽、高均为 0 时使用设备默认值。", 13));
        auto dimensions = Panel(true);
        cameraWidth_.Header(winrt::box_value(L"宽度"));
        cameraHeight_.Header(winrt::box_value(L"高度"));
        for (const auto& box : {cameraWidth_, cameraHeight_})
        {
            box.Minimum(0);
            box.Maximum(16384);
            box.Value(0);
            box.Width(95);
            dimensions.Children().Append(box);
            staticControls_.push_back(box);
        }
        staticControls_.push_back(camerasView_);
        cameraOptions.Children().Append(dimensions);
        cameraActions.Children().Append(SettingsButton(L"相机设置", cameraOptions, 260));

        auto devices = Panel();
        devices.Spacing(8);
        devices.Children().Append(ResponsivePair(
            cameras,
            Scroll(cameraActions, true),
            660,
            GridLengthHelper::Auto(),
            {1, GridUnitType::Star}
        ));
        auto fields = Panel();
        fields.Children().Append(Text(L"机器人 TCP 地址与连接参数", 16));
        auto address = Panel(true);
        host_.Header(winrt::box_value(L"机器人域名 / IP"));
        host_.Width(220);
        address.Children().Append(host_);
        auto robotTimeouts = Panel(true);
        auto recognition = Panel(true);
        const std::vector<std::tuple<NumberBox, const wchar_t*, double, double, double>> boxes = {
            {port_, L"端口", 0, 65535, 1},
            {areaTolerance_, L"面积误差 %", 0, 100, 1},
            {perimeterTolerance_, L"周长误差 %", 0, 100, 1},
            {samplingHz_, L"采样 Hz", .1, 20, .1},
            {connectTimeout_, L"连接超时 s", 1, 60, 1},
            {sendTimeout_, L"发送超时 s", 1, 60, 1}
        };
        for (const auto& [box, label, minimum, maximum, step] : boxes)
        {
            box.Header(winrt::box_value(label));
            box.Minimum(minimum);
            box.Maximum(maximum);
            box.SmallChange(step);
            box.Width(120);
        }
        address.Children().Append(port_);
        robotTimeouts.Children().Append(connectTimeout_);
        robotTimeouts.Children().Append(sendTimeout_);
        recognition.Children().Append(areaTolerance_);
        recognition.Children().Append(perimeterTolerance_);
        recognition.Children().Append(samplingHz_);
        fields.Children().Append(Scroll(address, true));
        fields.Children().Append(Scroll(robotTimeouts, true));
        fields.Children().Append(Text(L"识别与采样", 16));
        fields.Children().Append(Scroll(recognition, true));
        robotControls_ = {host_, port_, connectTimeout_, sendTimeout_};
        runControls_ = {areaTolerance_, perimeterTolerance_, samplingHz_};
        auto connections = Panel(true);
        connectRobot_ = Command(
            L"连接执行端",
            [this]
            {
                ConnectRobot();
            },
            false
        );
        disconnectRobot_ = Command(
            L"断开",
            [this]
            {
                DisconnectRobot();
            },
            false
        );
        autoStart_ = Command(
            L"开始自动识别",
            [this]
            {
                StartAutomatic();
            },
            false,
            CommandAppearance::Primary
        );
        autoStop_ = Command(
            L"停止识别",
            [this]
            {
                StopDevices();
            },
            false
        );
        connections.Children().Append(connectRobot_);
        connections.Children().Append(disconnectRobot_);
        connections.Children().Append(
            SettingsButton(L"执行设置", BuildExecutionOptions(fields), 425)
        );
        auto runActions = Panel(true);
        runActions.Children().Append(autoStart_);
        runActions.Children().Append(autoStop_);
        robotState_.FontSize(13);
        robotState_.VerticalAlignment(VerticalAlignment::Center);
        runActions.Children().Append(robotState_);
        devices.Children().Append(ResponsivePair(
            connections,
            Scroll(runActions, true),
            710,
            GridLengthHelper::Auto(),
            {1, GridUnitType::Star}
        ));
        for (const auto& status : {workflowText_, twinState_})
        {
            status.FontSize(12);
            status.TextWrapping(TextWrapping::Wrap);
            status.MaxLines(2);
            status.TextTrimming(TextTrimming::CharacterEllipsis);
            devices.Children().Append(status);
        }
        auto deviceCard = Card(devices);
        deviceCard.Padding({12, 10, 12, 10});
        Grid::SetRow(deviceCard, 1);
        page.Children().Append(deviceCard);

        auto image = BuildImageArea();
        workspaceTabs_.IsAddTabButtonVisible(false);
        workspaceTabs_.TabWidthMode(TabViewWidthMode::SizeToContent);
        const auto labelTemplate =
            root_.Resources().Lookup(winrt::box_value(L"WorkspaceLabel")).as<DataTemplate>();
        const std::vector<std::pair<std::wstring, FrameworkElement>> tabs = {
            {L"产品库", BuildProducts()},
            {L"图像文件", BuildFiles()},
            {L"运行记录", BuildRuns()},
            {L"连续检测", BuildContinuous()}
        };
        for (const auto& [name, content] : tabs)
        {
            TabViewItem tab;
            tab.Header(winrt::box_value(name));
            tab.HeaderTemplate(labelTemplate);
            tab.IsClosable(false);
            tab.Content(content);
            workspaceTabs_.TabItems().Append(tab);
        }
        auto sidebar = Card(workspaceTabs_);
        sidebar.Padding({10, 10, 10, 10});
        auto workspace = ResponsivePair(
            image, sidebar, 780, {1, GridUnitType::Star}, {342, GridUnitType::Pixel}, true
        );
        Grid::SetRow(workspace, 2);
        page.Children().Append(workspace);
        return page;
    }

    FrameworkElement MainWindow::BuildImageArea()
    {
        Grid layout;
        layout.RowSpacing(8);
        for (int index = 0; index < 2; ++index)
        {
            RowDefinition row;
            row.Height(GridLengthHelper::Auto());
            layout.RowDefinitions().Append(row);
        }
        layout.RowDefinitions().Append(RowDefinition());
        RowDefinition bottom;
        bottom.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(bottom);
        auto tools = Panel(true);
        const auto imageCommand = [this](const wchar_t* label, Operation operation)
        {
            return Command(
                label,
                [this, operation]
                {
                    ProcessImage(operation);
                },
                true,
                CommandAppearance::Tool
            );
        };
        tools.Children().Append(imageCommand(L"原图", Operation::Original));
        tools.Children().Append(imageCommand(L"运行检测", Operation::Detect));
        tools.Children().Append(Command(
            L"YOLO 识别",
            [this]
            {
                RunYolo();
            },
            true,
            CommandAppearance::Tool
        ));
        auto processing = Panel();
        processing.Spacing(8);
        processing.Children().Append(Text(L"图像处理", 16));
        auto filters = Panel(true);
        filters.Children().Append(imageCommand(L"灰度", Operation::Grayscale));
        filters.Children().Append(imageCommand(L"滤波", Operation::Filter));
        filters.Children().Append(imageCommand(L"边缘", Operation::Edges));
        filters.Children().Append(imageCommand(L"轮廓", Operation::Contours));
        processing.Children().Append(filters);
        auto analysis = Panel(true);
        analysis.Children().Append(imageCommand(L"形态学", Operation::Morphology));
        analysis.Children().Append(imageCommand(L"直方图", Operation::Histogram));
        analysis.Children().Append(Command(
            L"选择模板",
            [this]
            {
                ChooseTemplate();
            },
            true,
            CommandAppearance::Tool
        ));
        analysis.Children().Append(imageCommand(L"模板匹配", Operation::Match));
        processing.Children().Append(analysis);
        auto processingButton = SettingsButton(L"更多图像工具", processing, 320);
        processingButton.Height(32);
        const auto popup = winrt::make_weak(processingButton.Flyout());
        for (const auto& group : {filters, analysis})
        {
            for (const auto& child : group.Children())
            {
                child.as<Button>().Click(
                    [popup](const auto&, const auto&)
                    {
                        if (const auto flyout = popup.get())
                        {
                            flyout.Hide();
                        }
                    }
                );
            }
        }
        tools.Children().Append(processingButton);

        auto zoom = Panel(true);
        zoom.Children().Append(Command(
            L"适应窗口",
            [this]
            {
                SetFit(true);
            },
            false,
            CommandAppearance::Tool
        ));
        zoom.Children().Append(Command(
            L"1 : 1",
            [this]
            {
                SetFit(false);
            },
            false,
            CommandAppearance::Tool
        ));
        layout.Children().Append(ResponsivePair(
            Scroll(tools, true), zoom, 490, {1, GridUnitType::Star}, GridLengthHelper::Auto()
        ));
        auto threshold = Panel(true);
        auto thresholdLabel = Text(L"阈值 / 下限", 13);
        thresholdLabel.VerticalAlignment(VerticalAlignment::Center);
        threshold.Children().Append(thresholdLabel);
        threshold_.Minimum(0);
        threshold_.Maximum(255);
        threshold_.StepFrequency(1);
        threshold_.Width(120);
        thresholdValue_.Minimum(0);
        thresholdValue_.Maximum(255);
        thresholdValue_.Width(68);
        invert_.Content(winrt::box_value(L"暗色前景"));
        threshold.Children().Append(threshold_);
        threshold.Children().Append(thresholdValue_);
        threshold.Children().Append(invert_);
        staticControls_.insert(staticControls_.end(), {threshold_, thresholdValue_, invert_});
        threshold_.ValueChanged(
            [this](const auto&, const auto& args)
            {
                SetThreshold(static_cast<int>(args.NewValue()));
            }
        );
        thresholdValue_.ValueChanged(
            [this](const auto&, const auto& args)
            {
                if (std::isfinite(args.NewValue()))
                {
                    SetThreshold(static_cast<int>(args.NewValue()));
                }
            }
        );
        const auto invertChanged = [this](const auto&, const auto&)
        {
            if (!syncThreshold_ && CanProcess(false))
            {
                preferences_.recipe.invert = invert_.IsChecked().Value() ? 1 : 0;
                InvalidateTraining();
                LoadRecipeFields();
                thresholdTimer_.Stop();
                thresholdTimer_.Start();
            }
        };
        invert_.Checked(invertChanged);
        invert_.Unchecked(invertChanged);
        auto thresholdScroll = Scroll(threshold, true);
        Grid::SetRow(thresholdScroll, 1);
        layout.Children().Append(thresholdScroll);
        Grid canvas;
        canvas.Background(Gradient({120, 220, 233, 246}, {70, 244, 252, 251}));
        canvas.CornerRadius({12, 12, 12, 12});
        previewImage_.Stretch(Stretch::Uniform);
        previewImage_.HorizontalAlignment(HorizontalAlignment::Center);
        previewImage_.VerticalAlignment(VerticalAlignment::Center);
        previewScroll_.Content(previewImage_);
        previewScroll_.ZoomMode(ZoomMode::Enabled);
        previewScroll_.MinZoomFactor(.1f);
        previewScroll_.MaxZoomFactor(8);
        previewScroll_.HorizontalScrollBarVisibility(ScrollBarVisibility::Auto);
        previewScroll_.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
        previewScroll_.SizeChanged(
            [this](const auto&, const auto&)
            {
                UpdateImageSize();
            }
        );
        emptyImage_.Text(L"打开图片或开始相机预览");
        emptyImage_.FontSize(16);
        emptyImage_.HorizontalAlignment(HorizontalAlignment::Center);
        emptyImage_.VerticalAlignment(VerticalAlignment::Center);
        emptyImage_.TextAlignment(TextAlignment::Center);
        emptyImage_.Opacity(.6);
        canvas.Children().Append(previewScroll_);
        canvas.Children().Append(emptyImage_);
        Grid::SetRow(canvas, 2);
        layout.Children().Append(canvas);
        sourceText_.FontSize(12);
        sourceText_.TextTrimming(TextTrimming::CharacterEllipsis);
        Grid::SetRow(sourceText_, 3);
        layout.Children().Append(sourceText_);
        auto imageCard = Card(layout);
        imageCard.Padding({12, 10, 12, 10});
        return imageCard;
    }

    FrameworkElement MainWindow::BuildProducts()
    {
        Grid layout;
        layout.RowSpacing(8);
        RowDefinition top;
        top.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(top);
        layout.RowDefinitions().Append(RowDefinition());
        RowDefinition bottom;
        bottom.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(bottom);
        auto header = Panel();
        auto editor = Panel();
        productName_.Header(winrt::box_value(L"产品名称"));
        productName_.PlaceholderText(L"例如：螺栓 A");
        productDirectory_.Header(winrt::box_value(L"产品保存目录"));
        editor.Children().Append(productName_);
        editor.Children().Append(productDirectory_);
        auto location = Panel(true);
        location.Children().Append(Command(
            L"选择目录",
            [this]
            {
                const auto path = PickFolder();
                if (!path.empty())
                {
                    productDirectory_.Text(path.wstring());
                    preferences_.productDirectory = path;
                }
            }
        ));
        location.Children().Append(Command(
            L"拍照建档",
            [this]
            {
                CaptureProduct();
            }
        ));
        editor.Children().Append(Scroll(location, true));
        const auto labelTemplate =
            root_.Resources().Lookup(winrt::box_value(L"WorkspaceLabel")).as<DataTemplate>();
        const auto appendAction = [&labelTemplate](const StackPanel& row, const Button& button)
        {
            button.ContentTemplate(labelTemplate);
            button.Height(34);
            button.MinWidth(68);
            button.Padding({8, 0, 8, 0});
            row.Children().Append(button);
        };
        auto measure = Panel(true);
        measure.Spacing(6);
        const auto measureButton = Command(
            L"轮廓测量",
            [this]
            {
                MeasureImage();
            }
        );
        ToolTipService::SetToolTip(
            measureButton, winrt::box_value(L"按当前视觉配方滤波并测量轮廓")
        );
        appendAction(measure, measureButton);
        saveProduct_ = Command(
            L"保存产品类",
            [this]
            {
                SaveProductClass();
            },
            false,
            CommandAppearance::Primary
        );
        appendAction(measure, saveProduct_);
        appendAction(measure, SettingsButton(L"建档设置", editor, 300));
        header.Children().Append(Scroll(measure, true));
        header.Spacing(6);
        measurementText_.FontSize(13);
        measurementText_.TextWrapping(TextWrapping::Wrap);
        header.Children().Append(measurementText_);
        layout.Children().Append(header);
        productsView_.SelectionMode(ListViewSelectionMode::Single);
        productsView_.SelectionChanged(
            [this](const auto&, const auto&)
            {
                const auto index = productsView_.SelectedIndex();
                if (index >= 0 && static_cast<std::size_t>(index) < products_.size())
                {
                    const auto& product = products_[index];
                    productDetails_.Text(
                        L"面积 " + std::to_wstring(product.area) + L" px² · 周长 "
                        + std::to_wstring(product.perimeter) + L" px"
                    );
                }
                else
                {
                    productDetails_.Text(L"");
                }
            }
        );
        Grid::SetRow(productsView_, 1);
        layout.Children().Append(productsView_);
        auto actions = Panel();
        actions.Spacing(6);
        productDetails_.FontSize(13);
        actions.Children().Append(productDetails_);
        auto buttons = Panel(true);
        buttons.Spacing(6);
        appendAction(
            buttons,
            Command(
                L"加载产品库",
                [this]
                {
                    LoadProductLibrary();
                }
            )
        );
        appendAction(
            buttons,
            Command(
                L"载入样本",
                [this]
                {
                    UseProduct();
                }
            )
        );
        appendAction(
            buttons,
            Command(
                L"移出库",
                [this]
                {
                    RemoveProduct();
                }
            )
        );
        actions.Children().Append(Scroll(buttons, true));
        Grid::SetRow(actions, 2);
        layout.Children().Append(actions);
        staticControls_.insert(
            staticControls_.end(), {productName_, productDirectory_, productsView_}
        );
        return layout;
    }

    FrameworkElement MainWindow::BuildFiles()
    {
        Grid layout;
        RowDefinition top;
        top.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(top);
        layout.RowDefinitions().Append(RowDefinition());
        RowDefinition bottom;
        bottom.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(bottom);
        search_.PlaceholderText(L"搜索文件名或路径");
        search_.TextChanged(
            [this](const auto&, const auto&)
            {
                FilterFiles();
            }
        );
        layout.Children().Append(search_);
        filesView_.SelectionChanged(
            [this](const auto&, const auto&)
            {
                const int index = filesView_.SelectedIndex();
                if (CanProcess(false) && index >= 0
                    && static_cast<std::size_t>(index) < visibleFiles_.size())
                {
                    LoadFile(visibleFiles_[index]);
                }
            }
        );
        Grid::SetRow(filesView_, 1);
        layout.Children().Append(filesView_);
        auto actions = Panel(true);
        actions.Children().Append(Command(
            L"关闭图像",
            [this]
            {
                CloseImage();
            }
        ));
        actions.Children().Append(Command(
            L"清空列表",
            [this]
            {
                files_.clear();
                FilterFiles();
                CloseImage();
            }
        ));
        auto actionsScroll = Scroll(actions, true);
        Grid::SetRow(actionsScroll, 2);
        layout.Children().Append(actionsScroll);
        staticControls_.insert(staticControls_.end(), {search_, filesView_});
        return layout;
    }

    FrameworkElement MainWindow::BuildRuns()
    {
        Grid layout;
        RowDefinition top;
        top.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(top);
        layout.RowDefinitions().Append(RowDefinition());
        auto actions = Panel();
        actions.Children().Append(Command(
            L"历史查询 / 图片追溯 / 统计",
            [this]
            {
                NavigateFeature(L"history");
            },
            false
        ));
        actions.Children().Append(Command(
            L"导出完整运行日志",
            [this]
            {
                ExportLog();
            }
        ));
        actions.Children().Append(Command(
            L"导出人工检测 CSV",
            [this]
            {
                ExportCsv();
            }
        ));
        actions.Children().Append(Command(
            L"会话检测统计",
            [this]
            {
                ShowStatistics();
            }
        ));
        layout.Children().Append(actions);
        runsView_.SelectionMode(ListViewSelectionMode::None);
        Grid::SetRow(runsView_, 1);
        layout.Children().Append(runsView_);
        return layout;
    }

    FrameworkElement MainWindow::BuildRecipe()
    {
        auto panel = Panel();
        panel.MaxWidth(1000);
        panel.HorizontalAlignment(HorizontalAlignment::Stretch);
        panel.Children().Append(Text(L"视觉配方", 28));
        panel.Children().Append(Text(L"建档和识别使用同一配方。修改后点击应用，再重新测量产品。"));
        Grid fields;
        fields.ColumnSpacing(24);
        fields.RowSpacing(10);
        fields.ColumnDefinitions().Append(ColumnDefinition());
        fields.ColumnDefinitions().Append(ColumnDefinition());
        int fieldIndex = 0;
        const auto addField = [&](const FrameworkElement& field)
        {
            const int row = fieldIndex / 2;
            if (fieldIndex % 2 == 0)
            {
                RowDefinition definition;
                definition.Height(GridLengthHelper::Auto());
                fields.RowDefinitions().Append(definition);
            }
            Grid::SetRow(field, row);
            Grid::SetColumn(field, fieldIndex % 2);
            fields.Children().Append(field);
            ++fieldIndex;
        };
        const auto choice = [&](const std::string& key,
                                const wchar_t* title,
                                const std::vector<std::pair<std::wstring, Json>>& options)
        {
            ComboBox box;
            box.Header(winrt::box_value(title));
            box.HorizontalAlignment(HorizontalAlignment::Stretch);
            for (const auto& [name, value] : options)
            {
                ComboBoxItem item;
                item.Content(winrt::box_value(name));
                item.Tag(winrt::box_value(winrt::to_hstring(value.dump())));
                box.Items().Append(item);
            }
            recipeChoices_.emplace(key, box);
            addField(box);
        };
        choice(
            "Filter",
            L"滤波算法",
            {{L"高斯", "Gaussian"},
             {L"中值", "Median"},
             {L"双边", "Bilateral"},
             {L"均值", "Mean"},
             {L"无滤波", "None"},
             {L"Sobel", "Sobel"},
             {L"Scharr", "Scharr"},
             {L"Prewitt", "Prewitt"},
             {L"Roberts", "Roberts"},
             {L"Laplacian", "Laplacian"},
             {L"LoG", "LoG"}}
        );
        choice(
            "Edge",
            L"轮廓来源",
            {{L"灰度阈值", "ThresholdContour"},
             {L"Canny", "Canny"},
             {L"Sobel", "Sobel"},
             {L"Scharr", "Scharr"},
             {L"Prewitt", "Prewitt"},
             {L"Roberts", "Roberts"},
             {L"Laplacian", "Laplacian"},
             {L"LoG", "LoG"}}
        );
        choice(
            "Segmentation",
            L"分割方式",
            {{L"固定阈值", "Fixed"}, {L"灰度区间", "Range"}, {L"Otsu", "Otsu"}}
        );
        choice(
            "Morphology", L"形态学", {{L"开运算", 0}, {L"闭运算", 1}, {L"腐蚀", 2}, {L"膨胀", 3}}
        );
        const std::vector<std::tuple<std::string, std::wstring, double, double, double>> numbers = {
            {"KernelSize", L"平滑核：3～31 奇数", 3, 31, 2},
            {"DerivativeKernelSize", L"微分核：3 / 5 / 7", 3, 7, 2},
            {"Threshold", L"阈值 / 区间下限", 0, 255, 1},
            {"ThresholdUpper", L"区间上限", 0, 255, 1},
            {"EdgeThreshold", L"梯度阈值", 0, 255, 1},
            {"EdgeClosingSize", L"边缘闭合核：3～15 奇数", 3, 15, 2},
            {"CannyLow", L"Canny 低阈值", 0, 254, 1},
            {"CannyHigh", L"Canny 高阈值", 1, 255, 1},
            {"GaussianSigma", L"高斯 Sigma（0 自动）", 0, 100, .1},
            {"BilateralSigmaColor", L"双边颜色 Sigma", .01, 1000, 1},
            {"BilateralSigmaSpace", L"双边空间 Sigma", .01, 1000, 1},
            {"MinArea", L"最小轮廓面积 px²", 0, 1e12, 10},
            {"MatchScore", L"模板通过分数", 0, 1, .01}
        };
        for (const auto& [key, label, minimum, maximum, step] : numbers)
        {
            NumberBox box;
            box.Header(winrt::box_value(label));
            box.Minimum(minimum);
            box.Maximum(maximum);
            box.SmallChange(step);
            box.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Inline);
            recipeNumbers_.emplace(key, box);
            addField(box);
        }
        for (const auto& [key, label] :
             {std::pair{"Invert", L"暗色 / 反选前景"},
              std::pair{"CloseEdgeGaps", L"闭运算连接边缘断点"}})
        {
            CheckBox box;
            box.Content(winrt::box_value(label));
            recipeChecks_.emplace(key, box);
            addField(box);
        }
        auto actions = Panel(true);
        actions.Children().Append(Command(
            L"应用配方",
            [this]
            {
                ApplyRecipe();
            },
            true,
            CommandAppearance::Primary
        ));
        actions.Children().Append(Command(
            L"撤销编辑",
            [this]
            {
                LoadRecipeFields();
            }
        ));
        actions.Children().Append(Command(
            L"恢复默认",
            [this]
            {
                preferences_.recipe = Settings();
                LoadRecipeFields();
                SyncThreshold();
                InvalidateTraining();
            }
        ));
        panel.Children().Append(actions);

        // 配方操作固定在顶部，参数独立滚动，避免保存按钮被长表单挤出视野。
        Grid page;
        page.RowSpacing(16);
        RowDefinition header;
        header.Height(GridLengthHelper::Auto());
        page.RowDefinitions().Append(header);
        page.RowDefinitions().Append(RowDefinition());
        page.Children().Append(panel);
        auto parameters = Scroll(Card(fields));
        Grid::SetRow(parameters, 1);
        page.Children().Append(parameters);
        ContentControl content;
        content.HorizontalContentAlignment(HorizontalAlignment::Stretch);
        content.VerticalContentAlignment(VerticalAlignment::Stretch);
        content.Content(page);
        return content;
    }

    FrameworkElement MainWindow::BuildHelp()
    {
        auto panel = Panel();
        panel.MaxWidth(950);
        panel.HorizontalAlignment(HorizontalAlignment::Left);
        panel.Children().Append(Text(L"关于与帮助", 28));
        panel.Children().Append(Card(Text(
            L"使用步骤\n\n1. 打开图片，或扫描相机并预览、采样。分辨率在相机设置中调整。\n"
            L"2. 在视觉配方中应用灰度、滤波与分割参数；更多图像工具提供模板匹配和直方图。\n"
            L"3. 测量单个有效目标，在产品库的建档设置中填写名称与目录，再保存产品类。\n"
            L"4. 在执行设置中选择沙盘或机器人 TCP，按需配置图片回放与采样。\n"
            L"5. 连接执行端，清空工位后开始自动识别。逐件结果在运行追溯与统计中查看。\n\n"
            L"无目标、多目标、无匹配、多个匹配或分辨率不一致时，不发送产品类型。\n"
            L"旧版彩色滤波产品需要载入样本并重新建档。",
            16
        )));
        const std::pair<const wchar_t*, const wchar_t*> shortcuts[] = {
            {L"Ctrl+O / Ctrl+Shift+I", L"打开图片"},
            {L"Ctrl+Shift+O", L"导入图片文件夹"},
            {L"Ctrl+S", L"保存图像"},
            {L"Ctrl+W", L"关闭图像"},
            {L"Ctrl+D", L"运行检测"},
            {L"Ctrl+Y", L"运行 YOLO 识别"},
            {L"Ctrl+R", L"恢复原图"},
            {L"F5", L"开始相机预览"},
            {L"F6", L"采样"},
            {L"Shift+F5 / Esc", L"停止预览或自动识别"},
            {L"Ctrl+0", L"适应窗口"},
            {L"Ctrl+1", L"按实际像素显示"},
            {L"Ctrl+L", L"搜索文件"},
            {L"Ctrl+Shift+E", L"导出检测记录 CSV"},
            {L"F1", L"打开关于与帮助"}
        };
        auto shortcutCard = Panel();
        shortcutCard.Children().Append(Text(L"快捷键", 18));
        Grid shortcutRows;
        shortcutRows.ColumnSpacing(24);
        shortcutRows.RowSpacing(5);
        ColumnDefinition keyColumn;
        keyColumn.Width(GridLengthHelper::Auto());
        shortcutRows.ColumnDefinitions().Append(keyColumn);
        shortcutRows.ColumnDefinitions().Append(ColumnDefinition());
        int index = 0;
        for (const auto& [key, description] : shortcuts)
        {
            RowDefinition row;
            row.Height(GridLengthHelper::Auto());
            shortcutRows.RowDefinitions().Append(row);

            auto keyLabel = Text(key, 14);
            keyLabel.FontWeight({600});
            Grid::SetRow(keyLabel, index);
            shortcutRows.Children().Append(keyLabel);

            auto descriptionLabel = Text(description, 14);
            Grid::SetColumn(descriptionLabel, 1);
            Grid::SetRow(descriptionLabel, index);
            shortcutRows.Children().Append(descriptionLabel);
            ++index;
        }
        shortcutCard.Children().Append(shortcutRows);
        panel.Children().Append(Card(shortcutCard));
        return Scroll(panel);
    }

    void MainWindow::Navigate(const std::wstring& page)
    {
        if (page != L"workspace" && page != L"history" && (previewing_ || automatic_))
        {
            StopDevices();
        }
        for (const auto& [name, content] : pages_)
        {
            content.Visibility(name == page ? Visibility::Visible : Visibility::Collapsed);
        }
        if (page == L"workspace")
        {
            UpdateImageSize();
        }
    }

    void MainWindow::LoadRecipeFields()
    {
        const auto json = RecipeJson(preferences_.recipe);
        for (const auto& [key, box] : recipeNumbers_)
        {
            box.Value(json.at(key).get<double>());
        }
        for (const auto& [key, box] : recipeChecks_)
        {
            box.IsChecked(json.at(key).get<bool>());
        }
        for (const auto& [key, box] : recipeChoices_)
        {
            for (std::uint32_t index = 0; index < box.Items().Size(); ++index)
            {
                const auto tag = box.Items().GetAt(index).as<ComboBoxItem>().Tag();
                if (winrt::to_string(winrt::unbox_value<winrt::hstring>(tag))
                    == json.at(key).dump())
                {
                    box.SelectedIndex(static_cast<int>(index));
                    break;
                }
            }
        }
    }

    Settings MainWindow::ReadRecipeFields()
    {
        auto json = RecipeJson(preferences_.recipe);
        for (const auto& [key, box] : recipeNumbers_)
        {
            const auto value = box.Value();
            if (!std::isfinite(value)
                || (json.at(key).is_number_integer() && std::trunc(value) != value))
            {
                throw std::invalid_argument("Recipe contains an empty or fractional integer field");
            }
            if (json.at(key).is_number_integer())
            {
                json[key] = static_cast<int>(value);
            }
            else
            {
                json[key] = value;
            }
        }
        for (const auto& [key, box] : recipeChecks_)
        {
            json[key] = box.IsChecked().Value();
        }
        for (const auto& [key, box] : recipeChoices_)
        {
            const auto tag = box.SelectedItem().as<ComboBoxItem>().Tag();
            json[key] = Json::parse(winrt::to_string(winrt::unbox_value<winrt::hstring>(tag)));
        }
        return ReadRecipe(json);
    }

    void MainWindow::ApplyRecipe()
    {
        const auto recipe = ReadRecipeFields();
        auto settings = preferences_;
        settings.recipe = recipe;
        RunBackground(
            L"正在保存视觉配方……",
            [this, settings]
            {
                if (!smoke_)
                {
                    settings.Save(dataDirectory_);
                }
            },
            [this, recipe]
            {
                preferences_.recipe = recipe;
                SyncThreshold();
                InvalidateTraining();
                status_.Text(L"配方已应用，请重新测量需要建档的产品。");
            }
        );
    }
}
