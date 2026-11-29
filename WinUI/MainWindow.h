#pragma once

#include "pch.h"

#include <array>

namespace DigitalTwin::UI
{
    using namespace winrt::Microsoft::UI::Xaml;
    using namespace winrt::Microsoft::UI::Xaml::Controls;
    using namespace winrt::Microsoft::UI::Xaml::Media;
    using namespace winrt::Microsoft::UI::Xaml::Media::Imaging;
    using winrt::Windows::Foundation::IInspectable;

    enum class CommandAppearance
    {
        Standard,
        Primary,
        Tool,
        Stop
    };

    class MainWindow : public std::enable_shared_from_this<MainWindow>
    {
      public:
        explicit MainWindow(bool smoke, fs::path verificationDirectory);
        ~MainWindow();
        void Initialize();
        void Activate();

      private:
        Window window_{nullptr};
        Window imageToolWindow_{nullptr};
        FrameworkElement yoloToolBody_{nullptr};
        Grid root_{nullptr};
        Grid pageHost_{nullptr};
        NavigationView navigation_{nullptr};
        std::map<std::wstring, FrameworkElement> pages_;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue dispatcher_{nullptr};
        DispatcherTimer thresholdTimer_{nullptr};
        DispatcherTimer statusTimer_{nullptr};
        TextBlock status_;
        TextBlock activity_;
        TextBlock sourceText_;
        TextBlock measurementText_;
        std::array<TextBlock, 4> overviewValues_;
        TextBlock robotState_;
        Border activityLamp_;
        Border robotLamp_;
        StackPanel emptyPreview_;
        TextBlock productDetails_;
        Image previewImage_;
        ScrollViewer previewScroll_;
        Primitives::ToggleButton imageFocusToggle_;
        ListView productsView_;
        ListView filesView_;
        ListView runsView_;
        TabView workspaceTabs_;
        TextBox search_;
        TextBox productName_;
        TextBox productDirectory_;
        TextBox host_;
        NumberBox port_;
        NumberBox areaTolerance_;
        NumberBox perimeterTolerance_;
        NumberBox samplingHz_;
        NumberBox cameraWidth_;
        NumberBox cameraHeight_;
        NumberBox connectTimeout_;
        NumberBox sendTimeout_;
        ComboBox camerasView_;
        Slider threshold_;
        NumberBox thresholdValue_;
        CheckBox invert_;
        Button saveProduct_{nullptr};
        Button startPreview_{nullptr};
        Button stopPreview_{nullptr};
        Button sample_{nullptr};
        Button autoStart_{nullptr};
        Button autoStop_{nullptr};
        Button connectRobot_{nullptr};
        Button disconnectRobot_{nullptr};
        FrameworkElement recipePage_{nullptr};
        std::map<std::string, NumberBox> recipeNumbers_;
        std::map<std::string, ComboBox> recipeChoices_;
        std::map<std::string, CheckBox> recipeChecks_;
        std::vector<Control> staticControls_;
        std::vector<Control> robotControls_;
        std::vector<Control> runControls_;
        Preferences preferences_;
        std::vector<Product> products_;
        std::vector<fs::path> files_;
        std::vector<fs::path> visibleFiles_;
        std::vector<Json> manualRecords_;
        std::vector<CameraInfo> cameras_;
        std::vector<Json> automaticRecords_;
        cv::Mat source_;
        cv::Mat display_;
        cv::Mat template_;
        cv::Mat trainingOriginal_;
        cv::Mat latestFrame_;
        std::optional<Measurement> measurement_;
        Settings trainingRecipe_;
        Operation operation_ = Operation::Original;
        RobotClient robot_;
        std::jthread actionThread_;
        std::stop_source actionCancellation_;
        std::jthread deviceThread_;
        std::atomic<bool> framePending_ = false;
        bool busy_ = false;
        bool closing_ = false;
        bool allowClose_ = false;
        bool previewing_ = false;
        bool automatic_ = false;
        bool syncThreshold_ = false;
        bool fit_ = true;
        bool smoke_ = false;
        bool loaded_ = false;
        bool dialogOpen_ = false;
        unsigned int deviceGeneration_ = 0;
        std::int64_t sampleCount_ = 0;
        std::int64_t sentCount_ = 0;
        std::wstring sourceName_;
        fs::path dataDirectory_;
        fs::path verificationDirectory_;
        fs::path logPath_;
        Json manualYolo_ = DefaultYoloModel();
        Json automaticYoloDraft_ = DefaultYoloAutomation();
        Json lastYoloReport_ = nullptr;
        Json lastYoloSettings_;
        std::wstring lastYoloSource_;
        std::map<std::string, TextBox> featureText_;
        std::map<std::string, NumberBox> featureNumbers_;
        std::map<std::string, ComboBox> featureChoices_;
        std::map<std::string, CheckBox> featureChecks_;
        std::vector<Control> featureEditors_;
        ListView yoloResults_;
        ListView mappingView_;
        ListView continuousResults_;
        ListView historyView_;
        TextBlock historySummary_;
        TextBlock historyItemTitle_;
        TextBox historyDetails_;
        Image historyOriginal_;
        Image historyAnnotated_;
        TextBlock workflowText_;
        TextBlock twinState_;
        TextBox lastMessage_;
        HistoryResult historyResult_;
        fs::path historyDirectory_;
        std::size_t historyPage_ = 0;
        std::int64_t matchCount_ = 0;
        bool workflowFault_ = false;
        bool syncingFeatures_ = false;
        std::unique_ptr<TelemetryPublisher> telemetry_;
        HWND Handle() const;
        static HWND NativeHandle(const Window& window);
        static void SetWindowIcon(const Window& window);

        static TextBlock Text(const std::wstring& value, double size = 14);
        static void StyleTitleBar(const Window& window);
        static void StyleOperationDialog(const ContentDialog& dialog);
        void UpdateStatusColors(bool connected, bool remoteAlarm);
        static StackPanel Panel(bool horizontal = false);
        static ScrollViewer Scroll(const UIElement& content, bool horizontal = false);
        static Border Card(const UIElement& content);
        static StackPanel PopupHeading(const std::wstring& title, Symbol symbol);
        static ScrollViewer ImageToolBody(const UIElement& content);
        void ShowImageToolWindow(const std::wstring& title, const UIElement& body, int width);
        void CloseImageToolWindow();
        void OpenYoloTool();
        void StyleWorkspaceAction(const Button& button);
        static Grid ResponsivePair(
            const FrameworkElement& first,
            const FrameworkElement& second,
            double stackBelow,
            GridLength firstWidth,
            GridLength secondWidth,
            bool fillHeight = false
        );
        Button SettingsButton(
            const wchar_t* title, const UIElement& content, double width, Symbol symbol
        );
        Button Command(
            const std::wstring& title,
            std::function<void()> action,
            bool staticAction = true,
            CommandAppearance appearance = CommandAppearance::Standard
        );
        void BuildLayout();
        FrameworkElement BuildHome();
        FrameworkElement BuildWorkspace();
        FrameworkElement BuildImageArea();
        FrameworkElement BuildProducts();
        FrameworkElement BuildFiles();
        FrameworkElement BuildRuns();
        FrameworkElement BuildRecipe();
        FrameworkElement BuildHelp();
        FrameworkElement BuildYolo();
        FrameworkElement BuildAutomation();
        FrameworkElement BuildHistory();
        FrameworkElement BuildExecutionOptions(const UIElement& connectionFields);
        FrameworkElement BuildContinuous();
        void NavigateFeature(const std::wstring& key);
        TextBox FeatureText(StackPanel panel, const std::string& key, const wchar_t* title);
        NumberBox FeatureNumber(
            StackPanel panel,
            const std::string& key,
            const wchar_t* title,
            double minimum,
            double maximum,
            double value,
            double step = 1
        );
        CheckBox FeatureCheck(StackPanel panel, const std::string& key, const wchar_t* title);
        void BuildModelFields(StackPanel panel, const std::string& prefix);
        Json ReadModelFields(const std::string& prefix);
        void LoadModelFields(const std::string& prefix, const Json& settings);
        void LoadFeatureSettings();
        void RunYolo();
        void RunYolo(const Json& model);
        void ApplyYolo();
        void ExportYolo();
        void ApplyAutomation();
        void RefreshMappings();
        void RefreshFeatureProducts();
        void QueryRunHistory();
        void ShowHistoryPage(int delta = 0);
        void ShowHistoryItem();
        void ExportHistory(bool zip);
        void SaveHistoryPolicy();
        fs::path PickDataFile(const wchar_t* title, const wchar_t* filter, bool inToolWindow);
        void Navigate(const std::wstring& page);
        void RegisterShortcuts();
        void UpdateUi();
        void RunBackground(
            std::wstring message, std::function<void()> work, std::function<void()> complete = {}
        );
        bool CanProcess(bool requireImage = true);
        void ShowError(const std::string& message);
        winrt::fire_and_forget Message(std::wstring title, std::wstring message);
        winrt::fire_and_forget CloseAsync();
        void SetSource(cv::Mat image, std::wstring name);
        void ShowImage(const cv::Mat& image);
        void UpdateImageSize();
        void ZoomImageAtPointer(
            const winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs& args
        );
        void SetFit(bool fit);
        void InvalidateTraining();
        void ProcessImage(Operation operation);
        void MeasureImage();
        void SyncThreshold();
        void SetThreshold(int value);
        void LoadRecipeFields();
        Settings ReadRecipeFields();
        void ApplyRecipe();
        std::vector<fs::path> PickFiles(bool multiple);
        fs::path PickFolder();
        fs::path PickSave(
            const wchar_t* filter, const wchar_t* extension, const wchar_t* suggested
        );
        void ImportImages();
        void ImportFolder();
        void ImportPaths(const std::vector<fs::path>& paths);
        void LoadFile(const fs::path& path);
        void SaveImage();
        void ChooseTemplate();
        void FilterFiles();
        void CloseImage();
        void ShowProperties();
        void SaveProductClass();
        void LoadProductLibrary();
        void UseProduct();
        void RemoveProduct();
        void RefreshProducts();
        void SaveLibraryIndex();
        void ExportCsv();
        void ExportLog();
        void ShowStatistics();
        Preferences ReadAutomationFields();
        void DiscoverDevices();
        void StartPreview();
        void StopDevices();
        void SampleFrame();
        void CaptureProduct();
        void ConnectRobot();
        void DisconnectRobot();
        void StartAutomatic();
        void FinishDevice(unsigned int generation, const std::string& error);
        void PostPreview(cv::Mat frame, unsigned int generation);
        void RecordSample(AutomaticSample sample, cv::Mat frame);
        winrt::fire_and_forget Smoke();
    };
}
