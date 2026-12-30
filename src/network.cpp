#include "minikv/network.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace minikv {
namespace {

#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket invalid_socket = INVALID_SOCKET;
void close_socket(Socket socket) { closesocket(socket); }
int socket_error() { return WSAGetLastError(); }
#else
using Socket = int;
constexpr Socket invalid_socket = -1;
void close_socket(Socket socket) { ::close(socket); }
int socket_error() { return errno; }
#endif

Socket as_socket(std::intptr_t value) {
    return static_cast<Socket>(value);
}

std::intptr_t as_integer(Socket value) {
    return static_cast<std::intptr_t>(value);
}

bool start_winsock(std::string& error) {
#ifdef _WIN32
    WSADATA data;
    if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
        error = "failed to initialize Winsock";
        return false;
    }
#else
    (void)error;
#endif
    return true;
}

void stop_winsock() {
#ifdef _WIN32
    WSACleanup();
#endif
}

bool send_all(Socket socket, const char* data, std::size_t size) {
    while (size != 0) {
        const auto chunk = static_cast<int>(
            std::min<std::size_t>(size, static_cast<std::size_t>(std::numeric_limits<int>::max())));
#ifdef _WIN32
        const auto sent = ::send(socket, data, chunk, 0);
#else
#ifdef MSG_NOSIGNAL
        const auto sent = ::send(socket, data, static_cast<std::size_t>(chunk), MSG_NOSIGNAL);
#else
        const auto sent = ::send(socket, data, static_cast<std::size_t>(chunk), 0);
#endif
#endif
        if (sent <= 0) {
            return false;
        }
        data += sent;
        size -= static_cast<std::size_t>(sent);
    }
    return true;
}

enum class LineResult { Complete, Closed, TooLarge };

LineResult read_line(Socket socket, std::string& buffered, std::string& line,
                     std::size_t max_size) {
    for (;;) {
        const auto newline = buffered.find('\n');
        if (newline != std::string::npos) {
            if (newline > max_size) {
                return LineResult::TooLarge;
            }
            line.assign(buffered, 0, newline);
            buffered.erase(0, newline + 1);
            if (!line.empty() && line.back() == '\r') {
                line.pop_back();
            }
            return LineResult::Complete;
        }
        if (buffered.size() > max_size) {
            return LineResult::TooLarge;
        }
        char chunk[4096];
#ifdef _WIN32
        const auto received = ::recv(socket, chunk, static_cast<int>(sizeof(chunk)), 0);
#else
        const auto received = ::recv(socket, chunk, sizeof(chunk), 0);
#endif
        if (received <= 0) {
            return LineResult::Closed;
        }
        buffered.append(chunk, static_cast<std::size_t>(received));
    }
}

bool read_exact(Socket socket, std::string& buffered, std::size_t size, std::string& output) {
    if (buffered.size() >= size) {
        output.assign(buffered, 0, size);
        buffered.erase(0, size);
        return true;
    }
    output = std::move(buffered);
    buffered.clear();
    while (output.size() < size) {
        char chunk[4096];
        const auto remaining = size - output.size();
        const auto request = std::min(remaining, sizeof(chunk));
#ifdef _WIN32
        const auto received = ::recv(socket, chunk, static_cast<int>(request), 0);
#else
        const auto received = ::recv(socket, chunk, request, 0);
#endif
        if (received <= 0) {
            return false;
        }
        output.append(chunk, static_cast<std::size_t>(received));
    }
    return true;
}

bool send_response(Socket socket, const std::string& response) {
    const auto header = std::to_string(response.size()) + "\n";
    if (!send_all(socket, header.data(), header.size())) {
        return false;
    }
    if (!response.empty()) {
        return send_all(socket, response.data(), response.size());
    }
    return true;
}

void serve_client(Socket client, CommandProcessor& processor,
                  std::vector<Socket>& clients, std::mutex& clients_mutex,
                  std::size_t max_request_bytes) {
    std::string buffered;
    std::string request;
    bool authenticated = false;
    for (;;) {
        const auto read_result = read_line(client, buffered, request, max_request_bytes);
        if (read_result == LineResult::TooLarge) {
            send_response(client, "(error) request exceeds maximum size\n");
            break;
        }
        if (read_result == LineResult::Closed) {
            break;
        }
        const auto result = processor.execute_line(request, authenticated);
        if (!send_response(client, result.output)) {
            break;
        }
        if (result.close_connection) {
            break;
        }
    }
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        clients.erase(std::remove(clients.begin(), clients.end(), client), clients.end());
    }
    shutdown(client,
#ifdef _WIN32
             SD_BOTH
#else
             SHUT_RDWR
#endif
    );
    close_socket(client);
}

bool parse_response_size(const std::string& header, std::size_t& size) {
    if (header.empty()) {
        return false;
    }
    size = 0;
    for (char ch : header) {
        if (ch < '0' || ch > '9') {
            return false;
        }
        const auto digit = static_cast<std::size_t>(ch - '0');
        if (size > (std::numeric_limits<std::size_t>::max() - digit) / 10) {
            return false;
        }
        size = size * 10 + digit;
    }
    return size <= 64 * 1024 * 1024;
}

}  // namespace

int TcpServer::run(const std::string& host, std::uint16_t port, CommandProcessor& processor,
                   const volatile std::sig_atomic_t& stop_requested,
                   std::size_t max_request_bytes, std::size_t max_connections) {
    if (max_request_bytes == 0 || max_connections == 0) {
        return 2;
    }
    std::string error;
    if (!start_winsock(error)) {
        return 1;
    }

    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = 0;
    addrinfo* addresses = nullptr;
    const auto service = std::to_string(port);
    const auto lookup = getaddrinfo(host.c_str(), service.c_str(), &hints, &addresses);
    if (lookup != 0) {
        stop_winsock();
        return 1;
    }

    Socket listener = invalid_socket;
    for (auto* address = addresses; address != nullptr; address = address->ai_next) {
        listener = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (listener == invalid_socket) {
            continue;
        }
        int reuse = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR,
#ifdef _WIN32
                   reinterpret_cast<const char*>(&reuse),
#else
                   &reuse,
#endif
                   sizeof(reuse));
        if (::bind(listener, address->ai_addr, static_cast<int>(address->ai_addrlen)) == 0 &&
            ::listen(listener, SOMAXCONN) == 0) {
            break;
        }
        close_socket(listener);
        listener = invalid_socket;
    }
    freeaddrinfo(addresses);
    if (listener == invalid_socket) {
        stop_winsock();
        return 1;
    }

    sockaddr_storage local_address{};
#ifdef _WIN32
    int address_length = sizeof(local_address);
#else
    socklen_t address_length = sizeof(local_address);
#endif
    if (getsockname(listener, reinterpret_cast<sockaddr*>(&local_address), &address_length) == 0) {
        if (local_address.ss_family == AF_INET) {
            bound_port_.store(ntohs(reinterpret_cast<sockaddr_in*>(&local_address)->sin_port));
        } else if (local_address.ss_family == AF_INET6) {
            bound_port_.store(ntohs(reinterpret_cast<sockaddr_in6*>(&local_address)->sin6_port));
        }
    }

    std::vector<Socket> clients;
    std::vector<std::thread> workers;
    std::mutex clients_mutex;
    while (!stop_requested) {
        fd_set read_set;
        FD_ZERO(&read_set);
        FD_SET(listener, &read_set);
        timeval timeout{};
        timeout.tv_usec = 200000;
#ifdef _WIN32
        const auto ready = select(0, &read_set, nullptr, nullptr, &timeout);
#else
        const auto ready = select(listener + 1, &read_set, nullptr, nullptr, &timeout);
#endif
        if (ready < 0) {
#ifdef _WIN32
            continue;
#else
            if (errno == EINTR) {
                continue;
            }
            break;
#endif
        }
        if (ready == 0) {
            continue;
        }
        const auto client = ::accept(listener, nullptr, nullptr);
        if (client == invalid_socket) {
            continue;
        }
        bool accepted = false;
        {
            std::lock_guard<std::mutex> lock(clients_mutex);
            if (clients.size() < max_connections) {
                clients.push_back(client);
                accepted = true;
            }
        }
        if (!accepted) {
            send_response(client, "(error) maximum connections reached\n");
            close_socket(client);
            continue;
        }
        workers.emplace_back(serve_client, client, std::ref(processor), std::ref(clients),
                             std::ref(clients_mutex), max_request_bytes);
    }

    close_socket(listener);
    {
        std::lock_guard<std::mutex> lock(clients_mutex);
        for (const auto client : clients) {
            shutdown(client,
#ifdef _WIN32
                     SD_BOTH
#else
                     SHUT_RDWR
#endif
            );
        }
    }
    for (auto& worker : workers) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    stop_winsock();
    return 0;
}

std::uint16_t TcpServer::bound_port() const noexcept {
    return bound_port_.load();
}

TcpClient::TcpClient() : socket_(-1), winsock_started_(false) {}

TcpClient::~TcpClient() {
    close();
}

bool TcpClient::connect_to(const std::string& host, std::uint16_t port, std::string& error) {
    close();
    if (!start_winsock(error)) {
        return false;
    }
#ifdef _WIN32
    winsock_started_ = true;
#endif
    addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses = nullptr;
    const auto service = std::to_string(port);
    const auto lookup = getaddrinfo(host.c_str(), service.c_str(), &hints, &addresses);
    if (lookup != 0) {
        error = "cannot resolve server address";
        close();
        return false;
    }
    Socket connected = invalid_socket;
    for (auto* address = addresses; address != nullptr; address = address->ai_next) {
        connected = ::socket(address->ai_family, address->ai_socktype, address->ai_protocol);
        if (connected != invalid_socket &&
            ::connect(connected, address->ai_addr, static_cast<int>(address->ai_addrlen)) == 0) {
            break;
        }
        if (connected != invalid_socket) {
            close_socket(connected);
            connected = invalid_socket;
        }
    }
    freeaddrinfo(addresses);
    if (connected == invalid_socket) {
        error = "cannot connect to server (socket error " + std::to_string(socket_error()) + ")";
        close();
        return false;
    }
    socket_ = as_integer(connected);
    return true;
}

bool TcpClient::exchange(const std::string& request, std::string& response, std::string& error) {
    if (socket_ == -1) {
        error = "client is not connected";
        return false;
    }
    const auto framed_request = request + "\n";
    const auto socket = as_socket(socket_);
    if (!send_all(socket, framed_request.data(), framed_request.size())) {
        error = "failed to send request";
        return false;
    }
    std::string header;
    if (read_line(socket, receive_buffer_, header, 128) != LineResult::Complete) {
        error = "server closed connection before responding";
        return false;
    }
    std::size_t response_size = 0;
    if (!parse_response_size(header, response_size)) {
        error = "invalid response frame from server";
        return false;
    }
    if (!read_exact(socket, receive_buffer_, response_size, response)) {
        error = "server closed connection during response";
        return false;
    }
    return true;
}

void TcpClient::close() noexcept {
    if (socket_ != -1) {
        close_socket(as_socket(socket_));
        socket_ = -1;
    }
    receive_buffer_.clear();
    if (winsock_started_) {
        stop_winsock();
        winsock_started_ = false;
    }
}

}  // namespace minikv
