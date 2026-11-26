#include <WinSock2.h>
#include <Windows.h>
#include "Core.h"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace DigitalTwin
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        constexpr const char* TwinProtocol = "robot-vision-twin/execute-v1";

        DWORD PipeIo(
            HANDLE pipe,
            void* bytes,
            DWORD length,
            bool writing,
            Clock::time_point deadline,
            std::stop_token stop
        )
        {
            OVERLAPPED operation = {};
            operation.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
            if (!operation.hEvent)
            {
                throw std::runtime_error("无法创建管道事件");
            }
            DWORD transferred = 0;
            const BOOL started = writing ? WriteFile(pipe, bytes, length, &transferred, &operation)
                                         : ReadFile(pipe, bytes, length, &transferred, &operation);
            if (!started && GetLastError() != ERROR_IO_PENDING)
            {
                CloseHandle(operation.hEvent);
                throw std::runtime_error("沙盘管道已断开");
            }
            if (!started)
            {
                while (WaitForSingleObject(operation.hEvent, 20) == WAIT_TIMEOUT)
                {
                    if (stop.stop_requested() || Clock::now() >= deadline)
                    {
                        CancelIoEx(pipe, &operation);
                        WaitForSingleObject(operation.hEvent, INFINITE);
                        CloseHandle(operation.hEvent);
                        throw std::runtime_error(
                            stop.stop_requested() ? "沙盘通信已取消" : "沙盘通信超时"
                        );
                    }
                }
                if (!GetOverlappedResult(pipe, &operation, &transferred, FALSE))
                {
                    CloseHandle(operation.hEvent);
                    throw std::runtime_error("沙盘通信失败");
                }
            }
            CloseHandle(operation.hEvent);
            return transferred;
        }
    }

    void RobotClient::SetPipeName(std::wstring name)
    {
        if (IsConnected() || name.empty() || name.size() > 128
            || name.find_first_of(L"\\/") != std::wstring::npos)
        {
            throw std::invalid_argument("无效管道名或连接正在使用");
        }
        pipeName_ = std::move(name);
    }

    std::string RobotClient::ExecutionDomain() const
    {
        return simulation_ ? "TwinSimulation" : "RobotTcp";
    }

    Json RobotClient::RemoteState() const
    {
        std::lock_guard lock(feedbackMutex_);
        return remoteState_;
    }

    void RobotClient::ReceiveBytes(const char* bytes, std::size_t count, std::string& pending)
    {
        pending.append(bytes, count);
        for (auto newline = pending.find('\n'); newline != std::string::npos;
             newline = pending.find('\n'))
        {
            if (newline > 16384)
            {
                throw std::runtime_error("执行端回复超过长度限制");
            }
            const auto message = Json::parse(pending.substr(0, newline));
            pending.erase(0, newline + 1);
            std::lock_guard lock(feedbackMutex_);
            if (simulation_ && message.value("type", "") == "twin_state")
            {
                const auto bins = message.at("bins");
                const auto progress = message.at("robotProgress").get<double>();
                if (message.value("protocol", "") != TwinProtocol
                    || !message.value("simulationOnly", false) || !bins.is_array()
                    || bins.size() != 3 || !std::isfinite(progress) || progress < 0 || progress > 1
                    || message.at("inFlight").get<int>() < 0
                    || message.at("inFlight").get<int>() > 64 || message.at("sorted").get<int>() < 0
                    || message.value("alarm", std::string()).size() > 2048)
                {
                    throw std::runtime_error("当前连接不是受支持的沙盘仿真执行端");
                }
                for (const auto& bin : bins)
                {
                    if (bin.get<int>() < 0 || bin.get<int>() > 30)
                    {
                        throw std::runtime_error("沙盘仓位状态无效");
                    }
                }
                remoteState_ = message;
                lastState_ = Clock::now();
            }
            else
            {
                if (feedback_.size() >= 64)
                {
                    throw std::runtime_error("执行端反馈队列溢出");
                }
                feedback_.push_back(message);
                feedbackReady_.notify_all();
            }
        }
        if (pending.size() > 16384)
        {
            throw std::runtime_error("执行端回复超过长度限制");
        }
    }

    void RobotClient::StartMonitor()
    {
        monitor_ = std::jthread(
            [this](std::stop_token stop)
            {
                std::string pending;
                try
                {
                    while (!stop.stop_requested() && connected_)
                    {
                        char bytes[4096];
                        int count = 0;
                        {
                            std::lock_guard lock(socketMutex_);
                            if (!connected_)
                            {
                                break;
                            }
                            if (simulation_)
                            {
                                DWORD available = 0;
                                if (!PeekNamedPipe(
                                        reinterpret_cast<HANDLE>(pipe_),
                                        nullptr,
                                        0,
                                        nullptr,
                                        &available,
                                        nullptr
                                    ))
                                {
                                    throw std::runtime_error("沙盘管道已断开");
                                }
                                if (available)
                                {
                                    count = static_cast<int>(PipeIo(
                                        reinterpret_cast<HANDLE>(pipe_),
                                        bytes,
                                        std::min<DWORD>(available, sizeof(bytes)),
                                        false,
                                        Clock::now() + std::chrono::seconds(1),
                                        stop
                                    ));
                                }
                            }
                            else
                            {
                                fd_set ready;
                                FD_ZERO(&ready);
                                FD_SET(static_cast<SOCKET>(socket_), &ready);
                                timeval wait = {0, 10000};
                                const auto result = select(0, &ready, nullptr, nullptr, &wait);
                                if (result < 0)
                                {
                                    throw std::runtime_error("机器人读取失败");
                                }
                                if (result > 0)
                                {
                                    count =
                                        recv(static_cast<SOCKET>(socket_), bytes, sizeof(bytes), 0);
                                    if (count <= 0)
                                    {
                                        throw std::runtime_error("机器人连接已断开");
                                    }
                                }
                            }
                        }
                        if (count > 0)
                        {
                            ReceiveBytes(bytes, static_cast<std::size_t>(count), pending);
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(2));
                    }
                }
                catch (...)
                {
                    CloseSocket();
                }
            }
        );
    }

    std::string RobotClient::WriteRaw(
        const std::string& text, int timeoutSeconds, std::stop_token stop
    )
    {
        if (text.size() > 65536)
        {
            throw std::invalid_argument("执行端命令超过长度限制");
        }
        const auto bytes = text + "\n";
        std::lock_guard serial(sendMutex_);
        const auto deadline = Clock::now() + std::chrono::seconds(timeoutSeconds);
        std::size_t offset = 0;
        try
        {
            while (offset < bytes.size())
            {
                if (stop.stop_requested() || Clock::now() >= deadline)
                {
                    throw std::runtime_error(
                        stop.stop_requested() ? "执行端写入已取消" : "执行端写入超时"
                    );
                }
                std::lock_guard lock(socketMutex_);
                if (!connected_)
                {
                    throw std::runtime_error("执行端已断开");
                }
                if (simulation_)
                {
                    const auto count = PipeIo(
                        reinterpret_cast<HANDLE>(pipe_),
                        const_cast<char*>(bytes.data() + offset),
                        static_cast<DWORD>(bytes.size() - offset),
                        true,
                        deadline,
                        stop
                    );
                    if (!count)
                    {
                        throw std::runtime_error("沙盘写入失败");
                    }
                    offset += count;
                }
                else
                {
                    const int count = send(
                        static_cast<SOCKET>(socket_),
                        bytes.data() + offset,
                        static_cast<int>(bytes.size() - offset),
                        0
                    );
                    if (count > 0)
                    {
                        offset += count;
                    }
                    else if (count == SOCKET_ERROR && WSAGetLastError() == WSAEWOULDBLOCK)
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(1));
                    }
                    else
                    {
                        throw std::runtime_error("机器人写入失败");
                    }
                }
            }
        }
        catch (...)
        {
            CloseSocket();
            throw;
        }
        return text;
    }

    std::string RobotClient::Submit(
        const std::string& runId,
        std::int64_t sequence,
        const Decision& decision,
        const Preferences& settings,
        const std::string& itemId,
        std::stop_token stop
    )
    {
        return WriteRaw(
            RobotMessage(
                runId,
                sequence,
                decision,
                settings.requireRobotFeedback || simulation_ ? itemId : std::string(),
                ExecutionDomain(),
                simulation_ ? EncodePreview(decision.display) : std::string()
            ),
            settings.sendTimeout,
            stop
        );
    }

    std::string RobotClient::WaitForCompletion(
        const std::string& runId,
        std::int64_t sequence,
        const std::string& itemId,
        const Preferences& settings,
        std::function<void(std::string)> progress,
        std::stop_token stop
    )
    {
        bool accepted = false;
        auto deadline = Clock::now() + std::chrono::seconds(settings.feedbackTimeout);
        const std::string subject = simulation_ ? "沙盘仿真" : "机器人";
        if (progress)
        {
            progress("已发送，等待接收确认");
        }
        while (true)
        {
            if (stop.stop_requested())
            {
                throw std::runtime_error("等待执行反馈已取消");
            }
            if (Clock::now() >= deadline)
            {
                throw std::runtime_error(accepted ? "执行完成超时" : "接收确认超时");
            }
            Json message;
            {
                std::unique_lock lock(feedbackMutex_);
                if (feedback_.empty())
                {
                    if (!connected_)
                    {
                        throw std::runtime_error("等待反馈时执行端已断开");
                    }
                    feedbackReady_.wait_for(lock, std::chrono::milliseconds(20));
                    continue;
                }
                message = std::move(feedback_.front());
                feedback_.pop_front();
            }
            if (message.value("type", "") != "robot_feedback" || message.value("version", 0) != 2
                || _stricmp(message.value("runId", std::string()).c_str(), runId.c_str()) != 0
                || message.value("sequence", std::int64_t(-1)) != sequence
                || _stricmp(message.value("itemId", std::string()).c_str(), itemId.c_str()) != 0)
            {
                continue;
            }
            if (simulation_ && !message.value("simulationOnly", false))
            {
                throw std::runtime_error("沙盘反馈未声明仿真执行域");
            }
            const auto state = message.value("status", "");
            if (state == "busy" || state == "failed")
            {
                throw std::runtime_error(
                    subject + "反馈：" + state + " · " + message.value("message", "")
                );
            }
            if (state == "accepted" && !accepted)
            {
                accepted = true;
                deadline = Clock::now() + std::chrono::seconds(settings.completionTimeout);
                if (progress)
                {
                    progress(subject + "已接收");
                }
            }
            else if (state == "executing" && accepted)
            {
                if (progress)
                {
                    progress(subject + "执行中");
                }
            }
            else if (state == "completed" && accepted)
            {
                if (progress)
                {
                    progress(subject + "已完成");
                }
                return subject + "已完成";
            }
            else if (state != "accepted")
            {
                throw std::runtime_error("执行反馈状态或顺序无效");
            }
        }
    }

    void RobotClient::Exchange(
        const std::string& type,
        const std::vector<Product>& products,
        const Preferences& settings,
        std::stop_token stop
    )
    {
        const auto id = NewId();
        auto identities = Json::array();
        if (products.size() > 128)
        {
            throw std::invalid_argument("沙盘产品目录最多 128 类");
        }
        for (const auto& product : products)
        {
            identities.push_back({{"Id", product.id}, {"Name", product.name}});
        }
        WriteRaw(
            Json(
                {{"type", type},
                 {"protocol", TwinProtocol},
                 {"version", 1},
                 {"runId", id},
                 {"sequence", 0},
                 {"itemId", id},
                 {"products", identities}}
            ).dump(),
            settings.sendTimeout,
            stop
        );
        WaitForCompletion(id, 0, id, settings, {}, stop);
    }

    void RobotClient::Prepare(
        const std::vector<Product>& products, const Preferences& settings, std::stop_token stop
    )
    {
        if (simulation_)
        {
            Exchange("twin_session", products, settings, stop);
        }
    }

    void RobotClient::EndRun(const Preferences& settings, std::stop_token stop)
    {
        if (!simulation_)
        {
            return;
        }
        if (stop.stop_requested() || !connected_)
        {
            Disconnect();
            return;
        }
        try
        {
            auto bounded = settings;
            bounded.feedbackTimeout = 2;
            bounded.completionTimeout = 2;
            Exchange("twin_stop", {}, bounded, stop);
        }
        catch (...)
        {
            Disconnect();
            throw;
        }
    }
}
