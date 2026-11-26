#pragma once

#include "Vision.h"
#include "json.hpp"

#include <atomic>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>
#include <deque>
#include <condition_variable>
#include <chrono>

namespace DigitalTwin
{
    namespace fs = std::filesystem;
    using Json = nlohmann::json;

    fs::path ExecutableDirectory();
    std::string Sha256(const std::string& bytes);
    Json DefaultYoloModel();
    Json DefaultYoloAutomation();
    void ValidateYoloModel(const Json& model, bool requireFiles = true);

    std::string Utf8(const std::wstring& value);
    std::wstring Wide(const std::string& value);
    std::string NewId();
    std::string Timestamp();
    fs::path ApplicationData();
    std::string ReadText(const fs::path& path, std::uintmax_t limit = 1048576);
    void AtomicWrite(const fs::path& path, const std::string& text);
    cv::Mat ReadImage(const fs::path& path);
    void WriteImage(const fs::path& path, const cv::Mat& image);
    Json RecipeJson(const Settings& settings);
    Settings ReadRecipe(const Json& json);

    struct CameraInfo
    {
        int index = -1;
        std::wstring name;
        std::wstring deviceId;
    };

    std::vector<CameraInfo> DiscoverCameras();
    std::wstring CameraIdentity(std::wstring value);
    bool IsCameraCandidate(std::wstring description, std::wstring category);

    struct Preferences
    {
        Settings recipe;
        int cameraIndex = 0;
        std::wstring cameraId;
        std::wstring cameraName;
        std::string host = "192.168.0.1";
        int port = 0;
        double areaTolerance = 5;
        double perimeterTolerance = 5;
        double samplingHz = 1;
        int connectTimeout = 5;
        int sendTimeout = 3;
        fs::path productDirectory;
        bool useTwinSimulation = true;
        bool useImageSequence = false;
        fs::path imageSequenceDirectory;
        bool requireRobotFeedback = false;
        int stableFrames = 3;
        int feedbackTimeout = 5;
        int completionTimeout = 30;
        std::string engine = "Contour";
        Json yolo = DefaultYoloAutomation();
        bool telemetryEnabled = true;

        void ValidateAutomation(bool requireEndpoint = true) const;
        Json AutomationJson() const;
        void Save(const fs::path& directory) const;
        static Preferences Load(const fs::path& directory);
    };

    struct Product
    {
        int schemaVersion = 2;
        std::string id;
        std::string name;
        std::string createdAt;
        double area = 0;
        double perimeter = 0;
        int width = 0;
        int height = 0;
        Settings recipe;
        fs::path directory;

        void Validate() const;
        Json ToJson() const;
    };

    Product LoadProduct(const fs::path& directory);
    Product SaveProduct(
        const fs::path& parent,
        const std::string& name,
        const cv::Mat& original,
        const Measurement& measurement,
        const Settings& recipe
    );
    std::vector<Product> LoadProducts(
        const fs::path& directory, std::vector<std::string>* errors = nullptr
    );
    std::vector<Product> LoadIndex(const fs::path& path, std::vector<std::string>& errors);
    void SaveIndex(const fs::path& path, const std::vector<Product>& products);
    void ValidateRecognitionProducts(const std::vector<Product>& products);

    enum class RecognitionStatus
    {
        Recognized,
        NoMatch,
        Ambiguous,
        InvalidTarget,
        ResolutionMismatch
    };

    struct Decision
    {
        RecognitionStatus status = RecognitionStatus::NoMatch;
        std::optional<Product> product;
        double area = 0;
        double perimeter = 0;
        double areaError = 0;
        double perimeterError = 0;
        std::string description;
        cv::Mat display;
        bool isEmpty = false;
        bool hasGeometry = true;
        std::string method = "Contour";
        Json yoloEvidence = nullptr;
    };

    Decision Recognize(
        const cv::Mat& source,
        const std::vector<Product>& products,
        double areaTolerance,
        double perimeterTolerance,
        std::stop_token stop = {}
    );
    std::string RobotMessage(
        const std::string& runId,
        std::int64_t sequence,
        const Decision& decision,
        const std::string& itemId = {},
        const std::string& domain = "RobotTcp",
        const std::string& preview = {}
    );

    class RobotClient
    {
      public:
        RobotClient();
        ~RobotClient();
        RobotClient(const RobotClient&) = delete;
        RobotClient& operator=(const RobotClient&) = delete;

        void Connect(const Preferences& settings, std::stop_token stop = {});
        void Disconnect();
        bool IsConnected() const;
        std::string Send(
            const std::string& runId,
            std::int64_t sequence,
            const Decision& decision,
            int timeoutSeconds,
            std::stop_token stop = {}
        );
        void Prepare(
            const std::vector<Product>& products,
            const Preferences& settings,
            std::stop_token stop = {}
        );
        std::string Submit(
            const std::string& runId,
            std::int64_t sequence,
            const Decision& decision,
            const Preferences& settings,
            const std::string& itemId,
            std::stop_token stop = {}
        );
        std::string WaitForCompletion(
            const std::string& runId,
            std::int64_t sequence,
            const std::string& itemId,
            const Preferences& settings,
            std::function<void(std::string)> progress = {},
            std::stop_token stop = {}
        );
        void EndRun(const Preferences& settings, std::stop_token stop = {});
        std::string ExecutionDomain() const;
        Json RemoteState() const;
        void SetPipeName(std::wstring name);

      private:
        std::atomic<bool> connected_ = false;
        std::uintptr_t socket_ = static_cast<std::uintptr_t>(-1);
        mutable std::mutex socketMutex_;
        std::mutex sendMutex_;
        std::mutex disconnectMutex_;
        std::jthread monitor_;
        std::jthread heartbeat_;
        std::uintptr_t pipe_ = static_cast<std::uintptr_t>(-1);
        std::atomic<bool> simulation_ = false;
        std::wstring pipeName_ = L"RobotVisionSortingTwin.Execution.v1";
        mutable std::mutex feedbackMutex_;
        std::condition_variable_any feedbackReady_;
        std::deque<Json> feedback_;
        Json remoteState_ = nullptr;
        std::chrono::steady_clock::time_point lastState_;

        void CloseSocket();
        void StartMonitor();
        void ReceiveBytes(const char* bytes, std::size_t count, std::string& pending);
        std::string WriteRaw(const std::string& text, int timeoutSeconds, std::stop_token stop);
        void Exchange(
            const std::string& type,
            const std::vector<Product>& products,
            const Preferences& settings,
            std::stop_token stop
        );
    };

    struct AutomaticSample
    {
        std::string runId;
        std::int64_t sequence = 0;
        std::string time;
        Decision decision;
        bool sent = false;
        std::string message;
        double elapsedMs = 0;
        std::string itemId;
        std::string workflowState = "等待清空/到料";
        std::string executionDomain = "RobotTcp";

        Json ToJson() const;
    };

    using FrameSource = std::function<cv::Mat()>;
    using SampleCallback = std::function<void(AutomaticSample, cv::Mat)>;

    // 日志先落盘再通知界面；无法唯一识别时不会调用机器人发送入口。
    void RunAutomatic(
        FrameSource capture,
        const std::vector<Product>& products,
        const Preferences& settings,
        RobotClient& robot,
        const fs::path& logPath,
        SampleCallback report,
        std::stop_token stop
    );

    struct YoloResult
    {
        cv::Mat image;
        Json report;
    };

    class YoloSession
    {
      public:
        explicit YoloSession(const Json& settings);
        ~YoloSession();
        YoloResult Predict(const cv::Mat& source);
        const Json& Metadata() const;

      private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };

    class DetectionTracker
    {
      public:
        DetectionTracker(double minimumIou, int missingFrames);
        Json Update(const Json& detections);
        std::size_t ActiveCount() const;

      private:
        struct Track
        {
            std::int64_t id;
            Json detection;
            int missed;
        };

        std::vector<Track> tracks_;
        std::int64_t next_ = 0;
        double minimumIou_;
        int missingFrames_;
    };

    void ValidateYoloAutomation(
        const Preferences& settings, const std::vector<Product>& products, bool requireFiles = true
    );
    Decision EvaluateYolo(
        const cv::Mat& source,
        const YoloResult& result,
        const Preferences& settings,
        const std::vector<Product>& products,
        DetectionTracker& tracker,
        std::stop_token stop = {}
    );

    class ArrivalGate
    {
      public:
        explicit ArrivalGate(int stableFrames);
        bool Observe(bool empty, const std::string& productId, std::int64_t trackId = 0);
        const std::string& ItemId() const;
        bool IsArmed() const;

      private:
        int stableFrames_;
        int empty_ = 0;
        int present_ = 0;
        bool armed_ = false;
        std::string itemId_;
        std::string candidate_;
        std::int64_t track_ = 0;
    };

    struct FrameInput
    {
        FrameSource capture;
        bool sequential = false;
        std::function<bool()> simulationEmpty;
    };

    class FrameSequenceEnded : public std::exception
    {
    };

    FrameInput ProductSampleInput(const std::vector<Product>& products, int stableFrames);
    FrameInput ImageSequenceInput(const fs::path& directory);
    void RunSorting(
        FrameInput input,
        const std::vector<Product>& products,
        Preferences settings,
        RobotClient& robot,
        const fs::path& logPath,
        SampleCallback report,
        std::stop_token stop,
        std::function<void(std::string)> progress = {}
    );
    std::string EncodePreview(const cv::Mat& image);

    class TelemetryPublisher
    {
      public:
        explicit TelemetryPublisher(std::wstring pipeName = L"RobotVisionSortingTwin.v1");
        ~TelemetryPublisher();
        void SetSession(bool running, const std::vector<Product>& products);
        void Publish(const AutomaticSample& sample);
        void SetEnabled(bool enabled);

      private:
        std::mutex mutex_;
        Json session_;
        std::deque<AutomaticSample> queue_;
        std::jthread worker_;
        bool enabled_ = true;
        std::wstring pipeName_;
    };

    struct HistoryQuery
    {
        std::string from;
        std::string until;
        std::string product;
        std::string endpoint;
        std::string outcome;
    };

    struct HistoryResult
    {
        std::vector<Json> items;
        std::vector<std::string> warnings;
        Json summary;
    };

    Json DefaultHistorySettings();
    void ValidateHistorySettings(const Json& settings);
    HistoryResult QueryHistory(
        const fs::path& directory, const HistoryQuery& query, std::stop_token stop = {}
    );
    fs::path EvidencePath(const Json& item, const std::string& relative);
    std::string ReadHistoryContext(const Json& item);
    void ExportHistoryCsv(const fs::path& path, const std::vector<Json>& items);
    void ExportEvidenceZip(const fs::path& path, const Json& item);

    class RunTrace
    {
      public:
        RunTrace(
            const fs::path& log,
            const std::string& runId,
            const std::vector<Product>& products,
            const Preferences& settings,
            Json metadata = nullptr
        );
        void Observe(
            const std::string& id,
            std::int64_t sequence,
            const cv::Mat& original,
            const Decision& decision,
            bool decisive
        );
        void State(
            const std::string& state, const std::string& outcome, bool sent, double elapsedMs = 0
        );
        void Stop(const std::string& reason);

      private:
        fs::path directory_;
        fs::path root_;
        Json settings_;
        Json item_;
        std::string runId_;
        std::string hash_;
        std::string endpoint_;
        std::string domain_;
        bool Prune(std::uintmax_t incoming);
        void Save();
    };
}
