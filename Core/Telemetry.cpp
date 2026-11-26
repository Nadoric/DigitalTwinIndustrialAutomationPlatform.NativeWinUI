#include "Core.h"
#include <Windows.h>

namespace DigitalTwin
{
    namespace
    {
        void SendTelemetry(HANDLE pipe, const Json& message, std::stop_token stop)
        {
            const auto bytes = message.dump() + "\n";
            OVERLAPPED operation = {};
            operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!operation.hEvent)
            {
                throw std::runtime_error("遥测事件创建失败");
            }
            DWORD written = 0;
            const auto started = WriteFile(
                pipe, bytes.data(), static_cast<DWORD>(bytes.size()), &written, &operation
            );
            const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(1);
            if (!started && GetLastError() != ERROR_IO_PENDING)
            {
                CloseHandle(operation.hEvent);
                throw std::runtime_error("遥测连接已断开");
            }
            if (!started)
            {
                while (WaitForSingleObject(operation.hEvent, 20) == WAIT_TIMEOUT)
                {
                    if (stop.stop_requested() || std::chrono::steady_clock::now() >= deadline)
                    {
                        CancelIoEx(pipe, &operation);
                        WaitForSingleObject(operation.hEvent, INFINITE);
                        CloseHandle(operation.hEvent);
                        throw std::runtime_error("遥测写入超时或已取消");
                    }
                }
                if (!GetOverlappedResult(pipe, &operation, &written, FALSE))
                {
                    written = 0;
                }
            }
            CloseHandle(operation.hEvent);
            if (written != bytes.size())
            {
                throw std::runtime_error("遥测写入未完成");
            }
        }
    }

    TelemetryPublisher::TelemetryPublisher(std::wstring pipeName) : pipeName_(std::move(pipeName))
    {
        session_ = {
            {"Schema", "robot-vision-twin/v1"},
            {"Type", "session"},
            {"Running", false},
            {"Products", Json::array()}
        };
        worker_ = std::jthread(
            [this](std::stop_token stop)
            {
                HANDLE pipe = INVALID_HANDLE_VALUE;
                auto nextSession = std::chrono::steady_clock::now();
                auto nextConnection = nextSession;
                while (!stop.stop_requested())
                {
                    try
                    {
                        Json session;
                        std::optional<AutomaticSample> sample;
                        {
                            std::lock_guard lock(mutex_);
                            if (!enabled_)
                            {
                                if (pipe != INVALID_HANDLE_VALUE)
                                {
                                    CloseHandle(pipe);
                                    pipe = INVALID_HANDLE_VALUE;
                                }
                            }
                            else
                            {
                                session = session_;
                                if (!queue_.empty())
                                {
                                    sample = std::move(queue_.front());
                                    queue_.pop_front();
                                }
                            }
                        }
                        if (!session.is_null())
                        {
                            if (pipe == INVALID_HANDLE_VALUE
                                && std::chrono::steady_clock::now() >= nextConnection)
                            {
                                nextConnection = std::chrono::steady_clock::now()
                                                 + std::chrono::milliseconds(700);
                                const auto path = L"\\\\.\\pipe\\" + pipeName_;
                                pipe = CreateFileW(
                                    path.c_str(),
                                    GENERIC_WRITE,
                                    0,
                                    nullptr,
                                    OPEN_EXISTING,
                                    FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT
                                        | SECURITY_IDENTIFICATION,
                                    nullptr
                                );
                                if (pipe != INVALID_HANDLE_VALUE)
                                {
                                    std::lock_guard lock(mutex_);
                                    queue_.clear();
                                    sample.reset();
                                    nextSession = std::chrono::steady_clock::now();
                                }
                            }
                            if (pipe != INVALID_HANDLE_VALUE)
                            {
                                if (std::chrono::steady_clock::now() >= nextSession)
                                {
                                    session["Time"] = Timestamp();
                                    SendTelemetry(pipe, session, stop);
                                    nextSession =
                                        std::chrono::steady_clock::now() + std::chrono::seconds(1);
                                }
                                if (sample)
                                {
                                    const auto& decision = sample->decision;
                                    constexpr const char* statuses[] = {
                                        "Recognized",
                                        "NoMatch",
                                        "Ambiguous",
                                        "InvalidTarget",
                                        "ResolutionMismatch"
                                    };
                                    const Json message = {
                                        {"Schema", "robot-vision-twin/v1"},
                                        {"Type", "sample"},
                                        {"Running", session.at("Running")},
                                        {"RunId", sample->runId},
                                        {"Sequence", sample->sequence},
                                        {"ItemId",
                                         sample->itemId.empty() ? Json(nullptr)
                                                                : Json(sample->itemId)},
                                        {"WorkflowState", sample->workflowState},
                                        {"ExecutionDomain", sample->executionDomain},
                                        {"SupportsItemIdentity", true},
                                        {"Time", sample->time},
                                        {"Status", statuses[static_cast<int>(decision.status)]},
                                        {"ProductId",
                                         decision.product ? Json(decision.product->id)
                                                          : Json(nullptr)},
                                        {"ProductName",
                                         decision.product ? Json(decision.product->name)
                                                          : Json(nullptr)},
                                        {"Area",
                                         decision.hasGeometry ? Json(decision.area)
                                                              : Json(nullptr)},
                                        {"Perimeter",
                                         decision.hasGeometry ? Json(decision.perimeter)
                                                              : Json(nullptr)},
                                        {"Method", decision.method},
                                        {"Yolo", decision.yoloEvidence},
                                        {"Sent", sample->sent},
                                        {"ElapsedMs", sample->elapsedMs},
                                        {"ImageJpeg", EncodePreview(decision.display)}
                                    };
                                    SendTelemetry(pipe, message, stop);
                                }
                            }
                        }
                    }
                    catch (...)
                    {
                        if (pipe != INVALID_HANDLE_VALUE)
                        {
                            CloseHandle(pipe);
                            pipe = INVALID_HANDLE_VALUE;
                        }
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(20));
                }
                if (pipe != INVALID_HANDLE_VALUE)
                {
                    CloseHandle(pipe);
                }
            }
        );
    }

    TelemetryPublisher::~TelemetryPublisher()
    {
        worker_.request_stop();
        if (worker_.joinable())
        {
            worker_.join();
        }
    }

    void TelemetryPublisher::SetSession(bool running, const std::vector<Product>& products)
    {
        auto identities = Json::array();
        for (const auto& product : products)
        {
            if (identities.size() == 128)
            {
                break;
            }
            identities.push_back({{"Id", product.id}, {"Name", product.name}});
        }
        std::lock_guard lock(mutex_);
        session_["Running"] = running;
        session_["Products"] = identities;
    }

    void TelemetryPublisher::SetEnabled(bool enabled)
    {
        std::lock_guard lock(mutex_);
        enabled_ = enabled;
        if (!enabled)
        {
            queue_.clear();
        }
    }

    void TelemetryPublisher::Publish(const AutomaticSample& sample)
    {
        std::lock_guard lock(mutex_);
        if (!enabled_)
        {
            return;
        }
        if (queue_.size() == 16)
        {
            queue_.pop_front();
        }
        queue_.push_back(sample);
    }
}
