#include <WinSock2.h>
#include <WS2tcpip.h>

#include "Core.h"

#include <chrono>
#include <memory>

namespace DigitalTwin
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        bool WouldBlock(int error)
        {
            return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS;
        }

        void CheckStop(std::stop_token stop, Clock::time_point deadline)
        {
            if (stop.stop_requested())
            {
                throw std::runtime_error("Robot operation cancelled");
            }
            if (Clock::now() >= deadline)
            {
                throw std::runtime_error("Robot operation timed out");
            }
        }

        int Poll(SOCKET socket, bool writing)
        {
            fd_set ready;
            FD_ZERO(&ready);
            FD_SET(socket, &ready);
            fd_set failed = ready;
            timeval wait = {0, 50000};
            return select(
                0, writing ? nullptr : &ready, writing ? &ready : nullptr, &failed, &wait
            );
        }
    }

    RobotClient::RobotClient()
    {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0)
        {
            throw std::runtime_error("Unable to initialize Winsock");
        }
    }

    RobotClient::~RobotClient()
    {
        Disconnect();
        WSACleanup();
    }

    void RobotClient::Connect(const Preferences& settings, std::stop_token stop)
    {
        settings.ValidateAutomation();
        Disconnect();
        {
            std::lock_guard lock(feedbackMutex_);
            feedback_.clear();
            remoteState_ = nullptr;
            lastState_ = Clock::now();
        }
        simulation_ = settings.useTwinSimulation;
        if (simulation_)
        {
            const auto deadline = Clock::now() + std::chrono::seconds(settings.connectTimeout);
            const auto path = L"\\\\.\\pipe\\" + pipeName_;
            while (true)
            {
                CheckStop(stop, deadline);
                HANDLE candidate = CreateFileW(
                    path.c_str(),
                    GENERIC_READ | GENERIC_WRITE,
                    0,
                    nullptr,
                    OPEN_EXISTING,
                    FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION,
                    nullptr
                );
                if (candidate != INVALID_HANDLE_VALUE)
                {
                    std::lock_guard lock(socketMutex_);
                    pipe_ = reinterpret_cast<std::uintptr_t>(candidate);
                    connected_ = true;
                    break;
                }
                if (GetLastError() != ERROR_PIPE_BUSY && GetLastError() != ERROR_FILE_NOT_FOUND)
                {
                    throw std::runtime_error("无法连接本机沙盘执行管道");
                }
                WaitNamedPipeW(path.c_str(), 20);
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            StartMonitor();
            heartbeat_ = std::jthread(
                [this, settings](std::stop_token cancellation)
                {
                    auto due = Clock::now() + std::chrono::seconds(1);
                    while (!cancellation.stop_requested() && connected_)
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(20));
                        if (Clock::now() < due)
                        {
                            continue;
                        }
                        try
                        {
                            WriteRaw(
                                "{\"type\":\"twin_heartbeat\",\"version\":1}",
                                settings.sendTimeout,
                                cancellation
                            );
                            std::lock_guard lock(feedbackMutex_);
                            if (Clock::now() - lastState_ > std::chrono::seconds(4))
                            {
                                throw std::runtime_error("沙盘状态心跳超时");
                            }
                        }
                        catch (...)
                        {
                            CloseSocket();
                            break;
                        }
                        due += std::chrono::seconds(1);
                    }
                }
            );
            try
            {
                Exchange("twin_hello", {}, settings, stop);
            }
            catch (...)
            {
                Disconnect();
                throw;
            }
            return;
        }
        addrinfo hints = {};
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        hints.ai_family = AF_UNSPEC;
        addrinfo* addresses = nullptr;
        const auto port = std::to_string(settings.port);
        if (getaddrinfo(settings.host.c_str(), port.c_str(), &hints, &addresses) != 0)
        {
            throw std::runtime_error("Unable to resolve robot address");
        }
        const std::unique_ptr<addrinfo, decltype(&freeaddrinfo)> owner(addresses, freeaddrinfo);
        const auto deadline = Clock::now() + std::chrono::seconds(settings.connectTimeout);
        for (auto address = addresses; address; address = address->ai_next)
        {
            CheckStop(stop, deadline);
            SOCKET candidate =
                socket(address->ai_family, address->ai_socktype, address->ai_protocol);
            if (candidate == INVALID_SOCKET)
            {
                continue;
            }
            u_long nonblocking = 1;
            ioctlsocket(candidate, FIONBIO, &nonblocking);
            bool success = false;
            try
            {
                const int result =
                    connect(candidate, address->ai_addr, static_cast<int>(address->ai_addrlen));
                if (result == 0)
                {
                    success = true;
                }
                else if (WouldBlock(WSAGetLastError()))
                {
                    while (!success)
                    {
                        CheckStop(stop, deadline);
                        const int ready = Poll(candidate, true);
                        if (ready == SOCKET_ERROR)
                        {
                            break;
                        }
                        if (ready > 0)
                        {
                            int error = 0;
                            int length = sizeof(error);
                            success = getsockopt(
                                          candidate,
                                          SOL_SOCKET,
                                          SO_ERROR,
                                          reinterpret_cast<char*>(&error),
                                          &length
                                      ) == 0
                                      && error == 0;
                            break;
                        }
                    }
                }
            }
            catch (...)
            {
                closesocket(candidate);
                throw;
            }
            if (success)
            {
                {
                    std::lock_guard lock(socketMutex_);
                    socket_ = candidate;
                    connected_ = true;
                }
                StartMonitor();
                return;
            }
            closesocket(candidate);
        }
        throw std::runtime_error("Unable to connect to robot");
    }

    void RobotClient::CloseSocket()
    {
        std::lock_guard lock(socketMutex_);
        connected_ = false;
        if (pipe_ != static_cast<std::uintptr_t>(-1))
        {
            CancelIoEx(reinterpret_cast<HANDLE>(pipe_), nullptr);
            CloseHandle(reinterpret_cast<HANDLE>(pipe_));
            pipe_ = static_cast<std::uintptr_t>(-1);
        }
        feedbackReady_.notify_all();
        if (static_cast<SOCKET>(socket_) != INVALID_SOCKET)
        {
            shutdown(static_cast<SOCKET>(socket_), SD_BOTH);
            closesocket(static_cast<SOCKET>(socket_));
            socket_ = INVALID_SOCKET;
        }
    }

    void RobotClient::Disconnect()
    {
        std::lock_guard lifecycle(disconnectMutex_);
        heartbeat_.request_stop();
        monitor_.request_stop();
        CloseSocket();
        if (monitor_.joinable())
        {
            monitor_.join();
        }
        if (heartbeat_.joinable())
        {
            heartbeat_.join();
        }
    }

    bool RobotClient::IsConnected() const
    {
        return connected_;
    }

    std::string RobotClient::Send(
        const std::string& runId,
        std::int64_t sequence,
        const Decision& decision,
        int timeoutSeconds,
        std::stop_token stop
    )
    {
        return WriteRaw(RobotMessage(runId, sequence, decision), timeoutSeconds, stop);
    }
}
