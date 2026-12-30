#pragma once

#include "minikv/processor.hpp"

#include <atomic>
#include <csignal>
#include <cstdint>
#include <string>

namespace minikv {

class TcpServer {
public:
    int run(const std::string& host, std::uint16_t port, CommandProcessor& processor,
            const volatile std::sig_atomic_t& stop_requested,
            std::size_t max_request_bytes = 64 * 1024,
            std::size_t max_connections = 128);
    std::uint16_t bound_port() const noexcept;

private:
    std::atomic<std::uint16_t> bound_port_{0};
};

class TcpClient {
public:
    TcpClient();
    ~TcpClient();

    TcpClient(const TcpClient&) = delete;
    TcpClient& operator=(const TcpClient&) = delete;

    bool connect_to(const std::string& host, std::uint16_t port, std::string& error);
    bool exchange(const std::string& request, std::string& response, std::string& error);
    void close() noexcept;

private:
    std::intptr_t socket_;
    std::string receive_buffer_;
    bool winsock_started_;
};

}  // namespace minikv
