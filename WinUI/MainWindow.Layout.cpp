#include "MainWindow.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace DigitalTwin::UI
{
    namespace
    {
        using winrt::Windows::UI::Color;

        constexpr Color Base{255, 12, 19, 29};
        constexpr Color Recess{255, 14, 25, 36};
        constexpr Color PanelSurface{255, 24, 37, 51};
        constexpr Color PanelRim{255, 59, 87, 109};
        constexpr Color PanelEdge{255, 49, 72, 92};
        constexpr Color Ink{255, 226, 237, 247};
        constexpr Color Muted{255, 168, 188, 207};
        constexpr Color Signal{255, 111, 226, 238};
        constexpr Color Online{255, 125, 224, 177};
        constexpr Color Warning{255, 255, 205, 123};
        constexpr Color Alarm{255, 255, 160, 157};
        constexpr Color PrimaryInk{255, 7, 29, 40};
        constexpr Color PrimaryTop{255, 111, 231, 240};
        constexpr Color PrimaryBottom{255, 52, 182, 212};
        constexpr Color PrimaryEdge{255, 138, 231, 240};
        constexpr Color PrimaryHover{255, 136, 237, 243};
        constexpr Color PrimaryPressed{255, 55, 172, 194};

        AcrylicBrush PanelGlass()
        {
            AcrylicBrush brush;
            brush.TintColor({255, 26, 42, 57});
            brush.TintOpacity(.72);
            brush.TintLuminosityOpacity(.28);
            brush.FallbackColor(PanelSurface);
            return brush;
        }

        LinearGradientBrush Gradient(Color start, Color end)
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

        Border RecessFrame(const UIElement& child)
        {
            Border frame;
            frame.Background(SolidColorBrush(Recess));
            frame.BorderBrush(SolidColorBrush(PanelEdge));
            frame.BorderThickness({1, 1, 1, 1});
            frame.CornerRadius({7, 7, 7, 7});
            frame.Child(child);
            return frame;
        }

        StackPanel Indicator(const Border& lamp, const TextBlock& text)
        {
            StackPanel row;
            row.Orientation(Orientation::Horizontal);
            row.Spacing(7);
            row.VerticalAlignment(VerticalAlignment::Center);
            lamp.Width(7);
            lamp.Height(7);
            lamp.CornerRadius({4, 4, 4, 4});
            lamp.VerticalAlignment(VerticalAlignment::Center);
            text.VerticalAlignment(VerticalAlignment::Center);
            text.FontWeight({600});
            row.Children().Append(lamp);
            row.Children().Append(text);
            return row;
        }

        void SetInk(const TextBlock& label, Color color)
        {
            const auto brush = label.Foreground().try_as<SolidColorBrush>();
            if (!brush || brush.Color() != color)
            {
                label.Foreground(SolidColorBrush(color));
            }
        }

        void SetLamp(const Border& lamp, Color color)
        {
            const auto brush = lamp.Background().try_as<SolidColorBrush>();
            if (!brush || brush.Color() != color)
            {
                lamp.Background(SolidColorBrush(color));
            }
        }

        ResourceDictionary ConsoleResources()
        {
            // 使用 WinUI 原有控件模板，保留键盘焦点、悬停、按下和禁用状态。
            return Markup::XamlReader::Load(LR"glass(
<ResourceDictionary
    xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
    xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml">
    <Color x:Key="SystemAccentColor">#4AD9E8</Color>
    <SolidColorBrush x:Key="SystemControlHighlightAccentBrush" Color="#4AD9E8" />
    <SolidColorBrush x:Key="AccentFillColorDefaultBrush" Color="#4AD9E8" />
    <SolidColorBrush x:Key="ButtonBackground" Color="#202F40" />
    <SolidColorBrush x:Key="ButtonBackgroundPointerOver" Color="#2B4155" />
    <SolidColorBrush x:Key="ButtonBackgroundPressed" Color="#172736" />
    <SolidColorBrush x:Key="ButtonBackgroundDisabled" Color="#16212D" />
    <SolidColorBrush x:Key="ButtonBorderBrush" Color="#3A5064" />
    <SolidColorBrush x:Key="ButtonBorderBrushPointerOver" Color="#5C8B9D" />
    <SolidColorBrush x:Key="ButtonBorderBrushPressed" Color="#477487" />
    <SolidColorBrush x:Key="ButtonBorderBrushDisabled" Color="#293949" />
    <SolidColorBrush x:Key="ButtonForeground" Color="#E2EDF7" />
    <SolidColorBrush x:Key="ButtonForegroundPointerOver" Color="#F4FAFF" />
    <SolidColorBrush x:Key="ButtonForegroundPressed" Color="#A7EAF1" />
    <SolidColorBrush x:Key="ButtonForegroundDisabled" Color="#8494A5" />
    <SolidColorBrush x:Key="TextControlBackground" Color="#0F1B27" />
    <SolidColorBrush x:Key="TextControlBackgroundPointerOver" Color="#1B2E3D" />
    <SolidColorBrush x:Key="TextControlBackgroundFocused" Color="#101E2B" />
    <SolidColorBrush x:Key="TextControlBorderBrush" Color="#3A5064" />
    <SolidColorBrush x:Key="TextControlBorderBrushPointerOver" Color="#64869E" />
    <SolidColorBrush x:Key="TextControlBorderBrushFocused" Color="#4AD9E8" />
    <SolidColorBrush x:Key="TextControlForeground" Color="#E2EDF7" />
    <SolidColorBrush x:Key="ComboBoxBackground" Color="#152432" />
    <SolidColorBrush x:Key="ComboBoxBackgroundPointerOver" Color="#24394A" />
    <SolidColorBrush x:Key="ComboBoxBorderBrush" Color="#3A5064" />
    <SolidColorBrush x:Key="NavigationViewContentBackground" Color="Transparent" />
    <SolidColorBrush x:Key="NavigationViewExpandedPaneBackground" Color="#101925" />
    <SolidColorBrush x:Key="NavigationViewDefaultPaneBackground" Color="#101925" />
    <SolidColorBrush x:Key="NavigationViewItemBackgroundSelected" Color="#193445" />
    <SolidColorBrush x:Key="NavigationViewItemBackgroundSelectedPointerOver" Color="#244557" />
    <SolidColorBrush x:Key="TabViewBackground" Color="Transparent" />
    <SolidColorBrush x:Key="TabViewItemHeaderBackground" Color="Transparent" />
    <SolidColorBrush x:Key="TabViewItemHeaderBackgroundSelected" Color="#263A4D" />
    <SolidColorBrush x:Key="TabViewItemHeaderBackgroundPointerOver" Color="#1D2E3F" />
    <SolidColorBrush x:Key="TabViewItemHeaderForeground" Color="#AABCD0" />
    <SolidColorBrush x:Key="TabViewItemHeaderForegroundSelected" Color="#82E8F2" />
    <SolidColorBrush x:Key="TabViewItemHeaderBorderBrush" Color="Transparent" />
    <SolidColorBrush x:Key="TabViewItemHeaderBorderBrushSelected" Color="#36566E" />
    <SolidColorBrush x:Key="AccentFillColorSecondaryBrush" Color="#74E5EF" />
    <SolidColorBrush x:Key="AccentFillColorTertiaryBrush" Color="#2BB9C8" />
    <SolidColorBrush x:Key="TextOnAccentFillColorPrimaryBrush" Color="#081923" />
    <SolidColorBrush x:Key="NavigationViewSelectionIndicatorForeground" Color="#4AD9E8" />
    <SolidColorBrush x:Key="NavigationViewItemForegroundSelected" Color="#A5F3FA" />
    <SolidColorBrush x:Key="NavigationViewItemBackgroundPointerOver" Color="#1C2D3D" />
    <CornerRadius x:Key="ControlCornerRadius">6</CornerRadius>
    <CornerRadius x:Key="OverlayCornerRadius">10</CornerRadius>
    <Style x:Key="ConsoleButtonStyle" TargetType="Button">
        <Setter Property="Height" Value="36" />
        <Setter Property="MinWidth" Value="76" />
        <Setter Property="Padding" Value="13,0" />
        <Setter Property="FontSize" Value="13" />
        <Setter Property="CornerRadius" Value="6" />
        <Setter Property="BorderThickness" Value="1" />
        <Setter Property="Background" Value="{StaticResource ButtonBackground}" />
        <Setter Property="BorderBrush" Value="{StaticResource ButtonBorderBrush}" />
        <Setter Property="Foreground" Value="{StaticResource ButtonForeground}" />
        <Setter Property="VerticalAlignment" Value="Bottom" />
    </Style>
    <Style x:Key="ConsoleToolButtonStyle" TargetType="Button" BasedOn="{StaticResource ConsoleButtonStyle}">
        <Setter Property="Height" Value="32" />
        <Setter Property="MinWidth" Value="54" />
        <Setter Property="Padding" Value="11,0" />
        <Setter Property="CornerRadius" Value="5" />
        <Setter Property="Background" Value="#172634" />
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
        text.Foreground(SolidColorBrush(Ink));
        if (size >= 18)
        {
            text.FontWeight({600});
        }
        return text;
    }

    void MainWindow::StyleTitleBar(const Window& window)
    {
        using winrt::Microsoft::UI::Windowing::AppWindowTitleBar;
        using winrt::Windows::Foundation::IReference;
        if (!AppWindowTitleBar::IsCustomizationSupported())
        {
            return;
        }
        const auto color = [](Color value)
        {
            return winrt::box_value(value).as<IReference<Color>>();
        };
        const auto bar = window.AppWindow().TitleBar();
        bar.BackgroundColor(color(Base));
        bar.ForegroundColor(color(Ink));
        bar.InactiveBackgroundColor(color(Base));
        bar.InactiveForegroundColor(color(Muted));
        bar.ButtonBackgroundColor(color(Base));
        bar.ButtonForegroundColor(color(Ink));
        bar.ButtonHoverBackgroundColor(color({255, 41, 62, 79}));
        bar.ButtonHoverForegroundColor(color(Ink));
        bar.ButtonPressedBackgroundColor(color({255, 48, 80, 98}));
        bar.ButtonPressedForegroundColor(color(Ink));
        bar.ButtonInactiveBackgroundColor(color(Base));
        bar.ButtonInactiveForegroundColor(color(Muted));
    }

    void MainWindow::UpdateStatusColors(bool connected, bool remoteAlarm)
    {
        Color activity = Online;
        if (workflowFault_ || remoteAlarm)
        {
            activity = Alarm;
        }
        else if (busy_)
        {
            activity = Warning;
        }
        else if (automatic_ || previewing_)
        {
            activity = Signal;
        }
        const auto endpoint = connected ? Online : Muted;
        SetInk(activity_, activity);
        SetLamp(activityLamp_, activity);
        SetInk(robotState_, endpoint);
        SetLamp(robotLamp_, endpoint);
        SetInk(workflowText_, workflowFault_ ? Alarm : Signal);
        SetInk(twinState_, remoteAlarm ? Alarm : Muted);
    }

    void MainWindow::StyleOperationDialog(const ContentDialog& dialog)
    {
        dialog.RequestedTheme(ElementTheme::Dark);
        dialog.Background(SolidColorBrush(PanelSurface));
        dialog.Foreground(SolidColorBrush(Ink));
        dialog.BorderBrush(Gradient(PanelRim, PanelEdge));
        dialog.BorderThickness({1, 1, 1, 1});
        dialog.CornerRadius({11, 11, 11, 11});
        dialog.DefaultButton(ContentDialogButton::Close);

        // 局部资源同时覆盖主窗口和工具窗口中的原生弹窗模板。
        const auto resources = dialog.Resources();
        const auto setBrush = [&resources](const wchar_t* key, Color color)
        {
            resources.Insert(winrt::box_value(key), SolidColorBrush(color));
        };
        resources.Insert(
            winrt::box_value(L"AccentButtonBackground"), Gradient(PrimaryTop, PrimaryBottom)
        );
        setBrush(L"AccentButtonBackgroundPointerOver", PrimaryHover);
        setBrush(L"AccentButtonBackgroundPressed", PrimaryPressed);
        setBrush(L"AccentButtonBorderBrush", PrimaryEdge);
        setBrush(L"AccentButtonBorderBrushPointerOver", PrimaryEdge);
        setBrush(L"AccentButtonForeground", PrimaryInk);
        setBrush(L"AccentButtonForegroundPointerOver", PrimaryInk);
        setBrush(L"AccentButtonForegroundPressed", PrimaryInk);
        setBrush(L"ContentDialogSmokeFill", {174, 5, 11, 18});
        setBrush(L"ContentDialogTopOverlay", {15, 111, 226, 238});
        setBrush(L"ContentDialogSeparatorBorderBrush", PanelEdge);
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
        auto border = RecessFrame(content);
        border.Padding({16, 16, 16, 16});
        border.CornerRadius({11, 11, 11, 11});
        border.Background(PanelGlass());
        border.BorderBrush(Gradient(PanelRim, PanelEdge));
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

    StackPanel MainWindow::PopupHeading(const std::wstring& title, Symbol symbol)
    {
        auto heading = Panel(true);
        heading.Spacing(10);
        SymbolIcon icon(symbol);
        icon.Foreground(SolidColorBrush(Signal));
        icon.VerticalAlignment(VerticalAlignment::Center);
        heading.Children().Append(icon);
        auto label = Text(title, 18);
        label.VerticalAlignment(VerticalAlignment::Center);
        heading.Children().Append(label);
        return heading;
    }

    ScrollViewer MainWindow::ImageToolBody(const UIElement& content)
    {
        auto body = Scroll(Card(content));
        body.Padding({12, 12, 12, 12});
        body.Background(SolidColorBrush(Base));
        body.RequestedTheme(ElementTheme::Dark);
        return body;
    }

    void MainWindow::ShowImageToolWindow(
        const std::wstring& title, const UIElement& body, int width
    )
    {
        if (!imageToolWindow_)
        {
            imageToolWindow_ = Window();
            StyleTitleBar(imageToolWindow_);
            SetWindowIcon(imageToolWindow_);
            imageToolWindow_.AppWindow().Closing(
                [this](const auto&, const auto&)
                {
                    imageToolWindow_.Content(nullptr);
                }
            );
            imageToolWindow_.Closed(
                [this](const auto&, const auto&)
                {
                    imageToolWindow_ = nullptr;
                }
            );
        }
        if (imageToolWindow_.Content() != body)
        {
            imageToolWindow_.Title(title);
            imageToolWindow_.Content(body);
            imageToolWindow_.AppWindow().Resize({width, 640});
        }
        imageToolWindow_.Activate();
    }

    void MainWindow::CloseImageToolWindow()
    {
        if (const auto tool = imageToolWindow_)
        {
            tool.Content(nullptr);
            tool.Close();
        }
    }

    void MainWindow::StyleWorkspaceAction(const Button& button)
    {
        const auto templateValue = root_.Resources().Lookup(winrt::box_value(L"WorkspaceLabel"));
        button.ContentTemplate(templateValue.as<DataTemplate>());
        button.Height(34);
        button.Padding({8, 0, 8, 0});
        button.HorizontalContentAlignment(HorizontalAlignment::Left);
    }

    Button MainWindow::SettingsButton(
        const wchar_t* title, const UIElement& content, double width, Symbol symbol
    )
    {
        Button button;
        button.Style(root_.Resources().Lookup(winrt::box_value(L"ConsoleButtonStyle")).as<Style>());
        button.Content(winrt::box_value(title));
        auto panel = Panel();
        panel.Children().Append(PopupHeading(title, symbol));
        panel.Children().Append(content);
        auto body = Scroll(panel);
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
        const auto key = appearance == CommandAppearance::Tool ? L"ConsoleToolButtonStyle"
                                                               : L"ConsoleButtonStyle";
        button.Style(root_.Resources().Lookup(winrt::box_value(key)).as<Style>());
        button.Content(winrt::box_value(title));
        if (appearance == CommandAppearance::Primary || appearance == CommandAppearance::Stop)
        {
            const bool primary = appearance == CommandAppearance::Primary;
            const Color foreground = primary ? PrimaryInk : Alarm;
            const Color hover = primary ? PrimaryHover : Color{255, 86, 47, 52};
            const Color pressed = primary ? PrimaryPressed : Color{255, 56, 35, 41};
            if (primary)
            {
                button.Background(Gradient(PrimaryTop, PrimaryBottom));
                button.BorderBrush(SolidColorBrush(PrimaryEdge));
            }
            else
            {
                button.Background(SolidColorBrush({255, 66, 40, 46}));
                button.BorderBrush(SolidColorBrush({255, 137, 78, 83}));
            }
            button.Foreground(SolidColorBrush(foreground));
            for (const auto* state : {L"ButtonForegroundPointerOver", L"ButtonForegroundPressed"})
            {
                button.Resources().Insert(winrt::box_value(state), SolidColorBrush(foreground));
            }
            button.Resources().Insert(
                winrt::box_value(L"ButtonBackgroundPointerOver"), SolidColorBrush(hover)
            );
            button.Resources().Insert(
                winrt::box_value(L"ButtonBackgroundPressed"), SolidColorBrush(pressed)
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
        root_.Resources().MergedDictionaries().Append(ConsoleResources());
        root_.RowDefinitions().Append(RowDefinition());
        RowDefinition bottom;
        bottom.Height(GridLengthHelper::Auto());
        root_.RowDefinitions().Append(bottom);
        root_.RequestedTheme(ElementTheme::Dark);
        root_.Background(Gradient(Base, {255, 17, 32, 46}));

        navigation_ = NavigationView();
        navigation_.IsSettingsVisible(false);
        navigation_.OpenPaneLength(208);
        navigation_.CompactModeThresholdWidth(680);
        navigation_.ExpandedModeThresholdWidth(1150);
        navigation_.PaneTitle(L"数字孪生平台");
        navigation_.Background(SolidColorBrush({0, 0, 0, 0}));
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
        footer.Padding({18, 7, 18, 7});
        footer.ColumnSpacing(12);
        ColumnDefinition main;
        footer.ColumnDefinitions().Append(main);
        ColumnDefinition state;
        state.Width(GridLengthHelper::Auto());
        footer.ColumnDefinitions().Append(state);
        status_.Text(L"欢迎使用 · 请打开图像或连接相机");
        status_.TextTrimming(TextTrimming::CharacterEllipsis);
        status_.FontSize(12);
        status_.VerticalAlignment(VerticalAlignment::Center);
        status_.Foreground(SolidColorBrush(Muted));
        activity_.FontSize(12);
        footer.Children().Append(status_);
        auto mode = RecessFrame(Indicator(activityLamp_, activity_));
        mode.Padding({9, 4, 9, 4});
        Grid::SetColumn(mode, 1);
        footer.Children().Append(mode);
        Border statusBar;
        statusBar.Background(SolidColorBrush(Base));
        statusBar.BorderBrush(SolidColorBrush(PanelEdge));
        statusBar.BorderThickness({0, 1, 0, 0});
        statusBar.Child(footer);
        Grid::SetRow(statusBar, 1);
        root_.Children().Append(statusBar);
        NavigateFeature(L"home");
    }

    FrameworkElement MainWindow::BuildHome()
    {
        auto panel = Panel();
        panel.Spacing(16);
        panel.MaxWidth(1120);
        panel.HorizontalAlignment(HorizontalAlignment::Stretch);
        panel.Margin({0, 10, 0, 0});
        auto work = Panel();
        work.VerticalAlignment(VerticalAlignment::Center);
        auto section = Text(L"视觉分拣工作站", 13);
        section.Foreground(SolidColorBrush(Signal));
        work.Children().Append(section);
        work.Children().Append(Text(L"数字孪生工业自动化平台", 32));
        auto introduction = Text(L"采集工件图像、配置识别配方，并联动执行端完成分拣。", 14);
        introduction.Foreground(SolidColorBrush(Muted));
        work.Children().Append(introduction);
        work.Children().Append(Command(
            L"进入图像工作区",
            [this]
            {
                NavigateFeature(L"workspace");
            },
            false,
            CommandAppearance::Primary
        ));
        auto overview = Panel();
        overview.Spacing(8);
        overview.Children().Append(Text(L"运行概览", 18));
        Grid metrics;
        metrics.ColumnSpacing(8);
        metrics.RowSpacing(8);
        for (int index = 0; index < 2; ++index)
        {
            metrics.ColumnDefinitions().Append(ColumnDefinition());
            RowDefinition row;
            row.Height(GridLengthHelper::Auto());
            metrics.RowDefinitions().Append(row);
        }
        constexpr std::array labels{L"产品类", L"图像文件", L"采样帧数", L"已提交件数"};
        for (std::size_t index = 0; index < labels.size(); ++index)
        {
            auto metric = Panel();
            metric.Spacing(2);
            const auto& value = overviewValues_[index];
            value.Text(L"0");
            value.FontSize(27);
            value.FontWeight({600});
            value.Foreground(SolidColorBrush(Ink));
            auto label = Text(labels[index], 12);
            label.Foreground(SolidColorBrush(Muted));
            metric.Children().Append(label);
            metric.Children().Append(value);
            auto cell = RecessFrame(metric);
            cell.Padding({12, 8, 12, 8});
            Grid::SetRow(cell, static_cast<int>(index / 2));
            Grid::SetColumn(cell, static_cast<int>(index % 2));
            metrics.Children().Append(cell);
        }
        overview.Children().Append(metrics);
        auto hero = Card(
            ResponsivePair(work, overview, 700, {3, GridUnitType::Star}, {2, GridUnitType::Star})
        );
        hero.Padding({24, 22, 24, 22});
        hero.Background(Gradient({255, 25, 53, 70}, {255, 20, 33, 49}));
        hero.BorderBrush(Gradient({255, 69, 129, 149}, PanelEdge));
        panel.Children().Append(hero);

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
        imageFocusToggle_.Content(winrt::box_value(L"放大视图"));
        imageFocusToggle_.FontSize(13);
        imageFocusToggle_.Height(36);
        imageFocusToggle_.VerticalAlignment(VerticalAlignment::Bottom);
        ToolTipService::SetToolTip(
            imageFocusToggle_, winrt::box_value(L"临时收起图像工具和右侧面板")
        );
        files.Children().Append(Command(
            L"打开图片",
            [this]
            {
                ImportImages();
            },
            true,
            CommandAppearance::Primary
        ));
        files.Children().Append(imageFocusToggle_);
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
            false,
            CommandAppearance::Stop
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
        cameraActions.Children().Append(
            SettingsButton(L"相机设置", cameraOptions, 260, Symbol::Camera)
        );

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
            false,
            CommandAppearance::Stop
        );
        connections.Children().Append(connectRobot_);
        connections.Children().Append(disconnectRobot_);
        connections.Children().Append(
            SettingsButton(L"执行设置", BuildExecutionOptions(fields), 425, Symbol::Link)
        );
        auto runActions = Panel(true);
        runActions.Children().Append(autoStart_);
        runActions.Children().Append(autoStop_);
        robotState_.FontSize(13);
        runActions.Children().Append(Indicator(robotLamp_, robotState_));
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
            tab.VerticalContentAlignment(VerticalAlignment::Center);
            tab.IsClosable(false);
            tab.Content(content);
            workspaceTabs_.TabItems().Append(tab);
        }
        auto sidebar = Card(workspaceTabs_);
        sidebar.Padding({10, 10, 10, 10});
        Grid workspace;
        ColumnDefinition sidebarColumn;
        workspace.ColumnDefinitions().Append(ColumnDefinition());
        workspace.ColumnDefinitions().Append(sidebarColumn);
        RowDefinition imageRow;
        RowDefinition sidebarRow;
        workspace.RowDefinitions().Append(imageRow);
        workspace.RowDefinitions().Append(sidebarRow);
        workspace.Children().Append(image);
        workspace.Children().Append(sidebar);

        const auto arrange =
            [this, sidebar, sidebarColumn, imageRow, sidebarRow](const Grid& panel, double width)
        {
            const bool focused = imageFocusToggle_.IsChecked().Value();
            const bool stacked = !focused && width < 780;
            sidebar.Visibility(focused ? Visibility::Collapsed : Visibility::Visible);
            sidebarColumn.Width({focused || stacked ? 0.0 : 342.0, GridUnitType::Pixel});
            imageRow.Height({stacked ? 3.0 : 1.0, GridUnitType::Star});
            sidebarRow.Height(
                stacked ? GridLength{2, GridUnitType::Star} : GridLength{0, GridUnitType::Pixel}
            );
            panel.ColumnSpacing(focused || stacked ? 0 : 12);
            panel.RowSpacing(stacked ? 10 : 0);
            Grid::SetRow(sidebar, stacked ? 1 : 0);
            Grid::SetColumn(sidebar, stacked ? 0 : 1);
        };
        arrange(workspace, 780);
        workspace.SizeChanged(
            [arrange](const IInspectable& sender, const SizeChangedEventArgs& args)
            {
                const auto previous = args.PreviousSize().Width;
                const auto width = args.NewSize().Width;
                if (previous == 0 || (previous < 780) != (width < 780))
                {
                    arrange(sender.as<Grid>(), width);
                }
            }
        );
        const auto focusChanged = [this, workspace, arrange](const auto&, const auto&)
        {
            imageFocusToggle_.Content(
                winrt::box_value(imageFocusToggle_.IsChecked().Value() ? L"恢复布局" : L"放大视图")
            );
            arrange(workspace, workspace.ActualWidth());
        };
        imageFocusToggle_.Checked(focusChanged);
        imageFocusToggle_.Unchecked(focusChanged);
        Grid::SetRow(workspace, 2);
        page.Children().Append(workspace);
        return page;
    }

    FrameworkElement MainWindow::BuildImageArea()
    {
        Grid layout;
        layout.RowSpacing(6);
        RowDefinition actionsRow;
        actionsRow.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(actionsRow);
        RowDefinition thresholdRow;
        thresholdRow.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(thresholdRow);
        layout.RowDefinitions().Append(RowDefinition());
        RowDefinition sourceRow;
        sourceRow.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(sourceRow);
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
                OpenYoloTool();
            },
            true,
            CommandAppearance::Tool
        ));
        auto processing = Panel();
        processing.Spacing(6);
        auto toolsTitle = Text(L"图像工具", 14);
        toolsTitle.Foreground(SolidColorBrush(Muted));
        toolsTitle.Margin({5, 2, 0, 2});
        processing.Children().Append(toolsTitle);

        struct RecipePopupEditor
        {
            std::string key;
            NumberBox number{nullptr};
            ComboBox choice{nullptr};
            CheckBox check{nullptr};
        };

        const std::map<std::string, std::tuple<const wchar_t*, double, double, double>>
            numberFields = {
                {"KernelSize", {L"平滑核：3～31 奇数", 3, 31, 2}},
                {"DerivativeKernelSize", {L"微分核：3 / 5 / 7", 3, 7, 2}},
                {"Threshold", {L"阈值 / 区间下限", 0, 255, 1}},
                {"ThresholdUpper", {L"区间上限", 0, 255, 1}},
                {"EdgeThreshold", {L"梯度阈值", 0, 255, 1}},
                {"EdgeClosingSize", {L"边缘闭合核：3～15 奇数", 3, 15, 2}},
                {"CannyLow", {L"Canny 低阈值", 0, 254, 1}},
                {"CannyHigh", {L"Canny 高阈值", 1, 255, 1}},
                {"GaussianSigma", {L"高斯 Sigma（0 自动）", 0, 100, .1}},
                {"BilateralSigmaColor", {L"双边颜色 Sigma", .01, 1000, 1}},
                {"BilateralSigmaSpace", {L"双边空间 Sigma", .01, 1000, 1}},
                {"MinArea", {L"最小轮廓面积 px²", 0, 1e12, 10}},
                {"MatchScore", {L"模板通过分数", 0, 1, .01}}
            };
        const std::map<std::string, std::vector<std::pair<std::wstring, Json>>> choiceFields = {
            {"Filter",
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
              {L"LoG", "LoG"}}},
            {"Edge",
             {{L"灰度阈值", "ThresholdContour"},
              {L"Canny", "Canny"},
              {L"Sobel", "Sobel"},
              {L"Scharr", "Scharr"},
              {L"Prewitt", "Prewitt"},
              {L"Roberts", "Roberts"},
              {L"Laplacian", "Laplacian"},
              {L"LoG", "LoG"}}},
            {"Segmentation", {{L"固定阈值", "Fixed"}, {L"灰度区间", "Range"}, {L"Otsu", "Otsu"}}},
            {"Morphology", {{L"开运算", 0}, {L"闭运算", 1}, {L"腐蚀", 2}, {L"膨胀", 3}}}
        };
        const std::map<std::string, std::wstring> checkFields = {
            {"Invert", L"暗色 / 反选前景"}, {"CloseEdgeGaps", L"闭运算连接边缘断点"}
        };
        const auto appendRecipeTool =
            [this, &processing, &numberFields, &choiceFields, &checkFields](
                const wchar_t* label,
                Symbol symbol,
                Operation operation,
                std::vector<std::string> keys
            )
        {
            auto content = Panel();
            content.Spacing(8);
            const auto windowTitle = std::wstring(label) + L"参数";
            content.Children().Append(PopupHeading(windowTitle, symbol));
            auto editors = std::make_shared<std::vector<RecipePopupEditor>>();
            const auto initial = RecipeJson(preferences_.recipe);
            for (const auto& key : keys)
            {
                RecipePopupEditor editor;
                editor.key = key;
                if (const auto numberField = numberFields.find(key);
                    numberField != numberFields.end())
                {
                    const auto [title, minimum, maximum, step] = numberField->second;
                    editor.number = NumberBox();
                    editor.number.Header(winrt::box_value(title));
                    editor.number.Minimum(minimum);
                    editor.number.Maximum(maximum);
                    editor.number.SmallChange(step);
                    editor.number.Width(300);
                    editor.number.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Inline);
                    editor.number.Value(initial.at(key).get<double>());
                    content.Children().Append(editor.number);
                }
                else if (
                    const auto choiceField = choiceFields.find(key);
                    choiceField != choiceFields.end()
                )
                {
                    editor.choice = ComboBox();
                    editor.choice.Header(
                        winrt::box_value(
                            key == "Filter"         ? L"滤波算法"
                            : key == "Edge"         ? L"轮廓来源"
                            : key == "Segmentation" ? L"分割方式"
                                                    : L"形态学"
                        )
                    );
                    editor.choice.Width(320);
                    for (const auto& [name, value] : choiceField->second)
                    {
                        ComboBoxItem item;
                        item.Content(winrt::box_value(name));
                        item.Tag(winrt::box_value(winrt::to_hstring(value.dump())));
                        editor.choice.Items().Append(item);
                    }
                    const auto selected = initial.at(key).dump();
                    for (std::uint32_t index = 0; index < editor.choice.Items().Size(); ++index)
                    {
                        const auto item = editor.choice.Items().GetAt(index).as<ComboBoxItem>();
                        if (winrt::to_string(winrt::unbox_value<winrt::hstring>(item.Tag()))
                            == selected)
                        {
                            editor.choice.SelectedIndex(static_cast<int>(index));
                            break;
                        }
                    }
                    content.Children().Append(editor.choice);
                }
                else if (
                    const auto checkField = checkFields.find(key); checkField != checkFields.end()
                )
                {
                    editor.check = CheckBox();
                    editor.check.Content(winrt::box_value(checkField->second));
                    editor.check.IsChecked(initial.at(key).get<bool>());
                    content.Children().Append(editor.check);
                }
                editors->push_back(std::move(editor));
            }
            if (keys.empty())
            {
                content.Children().Append(Text(L"此操作没有额外参数。", 13));
            }
            auto body = ImageToolBody(content);
            const auto refreshEditors = [this, editors]
            {
                const auto recipe = RecipeJson(preferences_.recipe);
                for (const auto& editor : *editors)
                {
                    if (editor.number != nullptr)
                    {
                        editor.number.Value(recipe.at(editor.key).get<double>());
                    }
                    else if (editor.choice != nullptr)
                    {
                        const auto selected = recipe.at(editor.key).dump();
                        for (std::uint32_t index = 0; index < editor.choice.Items().Size(); ++index)
                        {
                            const auto item = editor.choice.Items().GetAt(index).as<ComboBoxItem>();
                            if (winrt::to_string(winrt::unbox_value<winrt::hstring>(item.Tag()))
                                == selected)
                            {
                                editor.choice.SelectedIndex(static_cast<int>(index));
                                break;
                            }
                        }
                    }
                    else
                    {
                        editor.check.IsChecked(recipe.at(editor.key).get<bool>());
                    }
                }
            };
            content.Children().Append(Command(
                L"应用并处理",
                [this, editors, operation]
                {
                    auto json = RecipeJson(preferences_.recipe);
                    for (const auto& editor : *editors)
                    {
                        if (editor.number != nullptr)
                        {
                            const double value = editor.number.Value();
                            if (!std::isfinite(value)
                                || (json.at(editor.key).is_number_integer()
                                    && std::trunc(value) != value))
                            {
                                throw std::invalid_argument("Recipe parameter is invalid");
                            }
                            if (json.at(editor.key).is_number_integer())
                            {
                                json[editor.key] = static_cast<int>(value);
                            }
                            else
                            {
                                json[editor.key] = value;
                            }
                        }
                        else if (editor.choice != nullptr)
                        {
                            const auto item = editor.choice.SelectedItem().as<ComboBoxItem>();
                            json[editor.key] = Json::parse(
                                winrt::to_string(winrt::unbox_value<winrt::hstring>(item.Tag()))
                            );
                        }
                        else
                        {
                            json[editor.key] = editor.check.IsChecked().Value();
                        }
                    }
                    const auto recipe = ReadRecipe(json);
                    Validate(recipe);
                    auto settings = preferences_;
                    settings.recipe = recipe;
                    RunBackground(
                        L"正在保存并应用图像参数……",
                        [this, settings]
                        {
                            if (!smoke_)
                            {
                                settings.Save(dataDirectory_);
                            }
                        },
                        [this, recipe, operation]
                        {
                            preferences_.recipe = recipe;
                            LoadRecipeFields();
                            SyncThreshold();
                            InvalidateTraining();
                            CloseImageToolWindow();
                            ProcessImage(operation);
                        }
                    );
                },
                true,
                CommandAppearance::Primary
            ));
            auto button = Command(
                label,
                [this, body, windowTitle, refreshEditors]
                {
                    refreshEditors();
                    ShowImageToolWindow(windowTitle, body, 440);
                },
                true,
                CommandAppearance::Tool
            );
            button.HorizontalAlignment(HorizontalAlignment::Stretch);
            processing.Children().Append(button);
        };
        appendRecipeTool(L"灰度", Symbol::Pictures, Operation::Grayscale, {});
        appendRecipeTool(
            L"滤波",
            Symbol::Filter,
            Operation::Filter,
            {"Filter", "KernelSize", "GaussianSigma", "BilateralSigmaColor", "BilateralSigmaSpace"}
        );
        appendRecipeTool(
            L"边缘",
            Symbol::Crop,
            Operation::Edges,
            {"Filter",
             "KernelSize",
             "GaussianSigma",
             "BilateralSigmaColor",
             "BilateralSigmaSpace",
             "Edge",
             "Segmentation",
             "Threshold",
             "ThresholdUpper",
             "Invert",
             "DerivativeKernelSize",
             "EdgeThreshold",
             "CannyLow",
             "CannyHigh",
             "CloseEdgeGaps",
             "EdgeClosingSize"}
        );
        appendRecipeTool(
            L"轮廓",
            Symbol::SelectAll,
            Operation::Contours,
            {"Filter",
             "KernelSize",
             "GaussianSigma",
             "BilateralSigmaColor",
             "BilateralSigmaSpace",
             "Edge",
             "Segmentation",
             "Threshold",
             "ThresholdUpper",
             "Invert",
             "DerivativeKernelSize",
             "EdgeThreshold",
             "CannyLow",
             "CannyHigh",
             "CloseEdgeGaps",
             "EdgeClosingSize",
             "MinArea"}
        );
        appendRecipeTool(
            L"形态学",
            Symbol::AllApps,
            Operation::Morphology,
            {"Segmentation", "Threshold", "ThresholdUpper", "Invert", "Morphology", "KernelSize"}
        );
        appendRecipeTool(L"直方图", Symbol::ShowResults, Operation::Histogram, {});
        auto chooseTemplate = Command(
            L"选择模板",
            [this]
            {
                ChooseTemplate();
            },
            true,
            CommandAppearance::Tool
        );
        chooseTemplate.HorizontalAlignment(HorizontalAlignment::Stretch);
        processing.Children().Append(chooseTemplate);
        appendRecipeTool(L"模板匹配", Symbol::Find, Operation::Match, {"MatchScore"});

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
        threshold_.Width(240);
        thresholdValue_.Minimum(0);
        thresholdValue_.Maximum(255);
        thresholdValue_.Width(78);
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
        auto thresholdBar = Scroll(threshold, true);
        Grid::SetRow(thresholdBar, 1);
        layout.Children().Append(thresholdBar);
        Grid canvas;
        canvas.Background(Gradient({255, 14, 27, 39}, {255, 9, 16, 25}));
        canvas.CornerRadius({7, 7, 7, 7});
        previewImage_.Stretch(Stretch::Uniform);
        previewImage_.HorizontalAlignment(HorizontalAlignment::Center);
        previewImage_.VerticalAlignment(VerticalAlignment::Center);
        previewScroll_.Content(previewImage_);
        previewScroll_.ZoomMode(ZoomMode::Enabled);
        previewScroll_.MinZoomFactor(.1f);
        previewScroll_.MaxZoomFactor(8);
        previewScroll_.HorizontalScrollBarVisibility(ScrollBarVisibility::Auto);
        previewScroll_.VerticalScrollBarVisibility(ScrollBarVisibility::Auto);
        previewScroll_.HorizontalContentAlignment(HorizontalAlignment::Center);
        previewScroll_.VerticalContentAlignment(VerticalAlignment::Center);
        const auto wheel = [this](
                               const IInspectable&,
                               const winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args
                           )
        {
            ZoomImageAtPointer(args);
        };
        previewImage_.PointerWheelChanged(wheel);
        canvas.PointerWheelChanged(wheel);
        previewScroll_.SizeChanged(
            [this](const auto&, const auto&)
            {
                UpdateImageSize();
            }
        );
        emptyPreview_.Spacing(12);
        emptyPreview_.Margin({12, 8, 12, 8});
        emptyPreview_.HorizontalAlignment(HorizontalAlignment::Center);
        emptyPreview_.VerticalAlignment(VerticalAlignment::Center);
        emptyPreview_.IsHitTestVisible(false);
        Grid reticle;
        reticle.Width(68);
        reticle.Height(48);
        for (const bool right : {false, true})
        {
            for (const bool bottom : {false, true})
            {
                Border corner;
                corner.Width(15);
                corner.Height(15);
                corner.HorizontalAlignment(
                    right ? HorizontalAlignment::Right : HorizontalAlignment::Left
                );
                corner.VerticalAlignment(
                    bottom ? VerticalAlignment::Bottom : VerticalAlignment::Top
                );
                corner.BorderBrush(SolidColorBrush(Signal));
                corner.BorderThickness(
                    {right ? 0.0 : 2.0, bottom ? 0.0 : 2.0, right ? 2.0 : 0.0, bottom ? 2.0 : 0.0}
                );
                reticle.Children().Append(corner);
            }
        }
        FontIcon camera;
        camera.FontFamily(FontFamily(L"Segoe MDL2 Assets"));
        camera.Glyph(L"\uE722");
        camera.FontSize(22);
        camera.Foreground(SolidColorBrush(Signal));
        reticle.Children().Append(camera);
        emptyPreview_.Children().Append(reticle);
        auto emptyHint = Text(L"打开图片或开始相机预览", 14);
        emptyHint.Foreground(SolidColorBrush(Muted));
        emptyHint.TextAlignment(TextAlignment::Center);
        emptyPreview_.Children().Append(emptyHint);
        canvas.Children().Append(previewScroll_);
        canvas.Children().Append(emptyPreview_);
        Grid imageContent;
        imageContent.ColumnSpacing(8);
        ColumnDefinition toolColumn;
        constexpr double toolWidth = 110;
        toolColumn.Width({toolWidth, GridUnitType::Pixel});
        ColumnDefinition previewColumn;
        previewColumn.Width({1, GridUnitType::Star});
        imageContent.ColumnDefinitions().Append(toolColumn);
        imageContent.ColumnDefinitions().Append(previewColumn);
        auto rail = RecessFrame(Scroll(processing));
        rail.Padding({6, 6, 6, 6});
        imageContent.Children().Append(rail);
        const auto showRail = [imageContent, toolColumn, rail](const auto& sender, const auto&)
        {
            const bool focused = sender.template as<Primitives::ToggleButton>().IsChecked().Value();
            rail.Visibility(focused ? Visibility::Collapsed : Visibility::Visible);
            toolColumn.Width({focused ? 0.0 : toolWidth, GridUnitType::Pixel});
            imageContent.ColumnSpacing(focused ? 0 : 8);
        };
        imageFocusToggle_.Checked(showRail);
        imageFocusToggle_.Unchecked(showRail);
        auto view = RecessFrame(canvas);
        Grid::SetColumn(view, 1);
        imageContent.Children().Append(view);
        Grid::SetRow(imageContent, 2);
        layout.Children().Append(imageContent);
        sourceText_.FontSize(12);
        sourceText_.Foreground(SolidColorBrush(Muted));
        sourceText_.TextTrimming(TextTrimming::CharacterEllipsis);
        Grid::SetRow(sourceText_, 3);
        layout.Children().Append(sourceText_);
        auto imageCard = Card(layout);
        imageCard.Padding({8, 8, 8, 8});
        return imageCard;
    }

    FrameworkElement MainWindow::BuildProducts()
    {
        Grid layout;
        layout.Margin({0, 6, 0, 0});
        layout.ColumnSpacing(10);
        ColumnDefinition actionColumn;
        actionColumn.Width(GridLengthHelper::Auto());
        layout.ColumnDefinitions().Append(actionColumn);
        layout.ColumnDefinitions().Append(ColumnDefinition());

        auto buttons = Panel();
        buttons.Width(102);
        buttons.Spacing(6);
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
        const auto appendAction = [this, &buttons](const Button& button)
        {
            StyleWorkspaceAction(button);
            button.HorizontalAlignment(HorizontalAlignment::Stretch);
            buttons.Children().Append(button);
        };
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
        appendAction(measureButton);
        saveProduct_ = Command(
            L"保存产品类",
            [this]
            {
                SaveProductClass();
            },
            false,
            CommandAppearance::Primary
        );
        appendAction(saveProduct_);
        appendAction(SettingsButton(L"建档设置", editor, 300, Symbol::Save));
        appendAction(Command(
            L"加载产品库",
            [this]
            {
                LoadProductLibrary();
            }
        ));
        appendAction(Command(
            L"载入样本",
            [this]
            {
                UseProduct();
            }
        ));
        appendAction(Command(
            L"移出库",
            [this]
            {
                RemoveProduct();
            }
        ));
        layout.Children().Append(Scroll(buttons));

        Grid details;
        details.RowSpacing(6);
        RowDefinition top;
        top.Height(GridLengthHelper::Auto());
        details.RowDefinitions().Append(top);
        details.RowDefinitions().Append(RowDefinition());
        RowDefinition bottom;
        bottom.Height(GridLengthHelper::Auto());
        details.RowDefinitions().Append(bottom);
        measurementText_.FontSize(13);
        measurementText_.TextWrapping(TextWrapping::Wrap);
        details.Children().Append(measurementText_);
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
        details.Children().Append(productsView_);
        productDetails_.FontSize(13);
        productDetails_.TextWrapping(TextWrapping::Wrap);
        Grid::SetRow(productDetails_, 2);
        details.Children().Append(productDetails_);
        Grid::SetColumn(details, 1);
        layout.Children().Append(details);
        staticControls_.insert(
            staticControls_.end(), {productName_, productDirectory_, productsView_}
        );
        return layout;
    }

    FrameworkElement MainWindow::BuildFiles()
    {
        Grid layout;
        layout.Margin({0, 6, 0, 0});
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
        const auto closeImage = Command(
            L"关闭图像",
            [this]
            {
                CloseImage();
            }
        );
        const auto clearList = Command(
            L"清空列表",
            [this]
            {
                files_.clear();
                FilterFiles();
                CloseImage();
            }
        );
        for (const auto& button : {closeImage, clearList})
        {
            StyleWorkspaceAction(button);
            actions.Children().Append(button);
        }
        auto actionsScroll = Scroll(actions, true);
        Grid::SetRow(actionsScroll, 2);
        layout.Children().Append(actionsScroll);
        staticControls_.insert(staticControls_.end(), {search_, filesView_});
        return layout;
    }

    FrameworkElement MainWindow::BuildRuns()
    {
        Grid layout;
        layout.Margin({0, 6, 0, 0});
        RowDefinition top;
        top.Height(GridLengthHelper::Auto());
        layout.RowDefinitions().Append(top);
        layout.RowDefinitions().Append(RowDefinition());
        auto actions = Panel();
        actions.Spacing(6);
        actions.HorizontalAlignment(HorizontalAlignment::Left);
        const auto append = [this, &actions](const Button& button)
        {
            StyleWorkspaceAction(button);
            button.HorizontalAlignment(HorizontalAlignment::Stretch);
            actions.Children().Append(button);
        };
        append(Command(
            L"历史查询 / 图片追溯 / 统计",
            [this]
            {
                NavigateFeature(L"history");
            },
            false
        ));
        append(Command(
            L"导出完整运行日志",
            [this]
            {
                ExportLog();
            }
        ));
        append(Command(
            L"导出人工检测 CSV",
            [this]
            {
                ExportCsv();
            }
        ));
        append(Command(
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
