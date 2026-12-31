#include "minikv/network.hpp"
#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

namespace {

std::size_t percentile_index(std::size_t count, double percentile) {
    const auto rank = static_cast<std::size_t>(std::ceil(percentile * count));
    return std::max<std::size_t>(1, rank) - 1;
}

bool parse_count(const char* text, std::size_t& count) {
    const auto* end = text + std::char_traits<char>::length(text);
    const auto result = std::from_chars(text, end, count);
    return result.ec == std::errc{} && result.ptr == end && count > 0;
}

}  // namespace

int main(int argc, char** argv) {
    std::size_t operations = 1000;
    const bool fsync = argc == 3 && std::string(argv[2]) == "fsync";
    if (argc > 3 || (argc == 3 && !fsync) || (argc >= 2 && !parse_count(argv[1], operations))) {
        std::cerr << "usage: minikv-bench [positive-operation-count] [fsync]\n";
        return 2;
    }

    const auto path = (std::filesystem::temp_directory_path() /
                       ("minikv-bench-" + std::to_string(
                           std::chrono::steady_clock::now().time_since_epoch().count()) +
                        ".aof")).string();
    minikv::Storage storage;
    minikv::Persistence persistence(path, fsync);
    minikv::CommandProcessor processor(storage, persistence);
    minikv::TcpServer server;
    volatile std::sig_atomic_t stop_requested = 0;
    int server_result = -1;
    std::thread server_thread(
        [&] { server_result = server.run("127.0.0.1", 0, processor, stop_requested); });
    for (int attempt = 0; attempt < 100 && server.bound_port() == 0; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (server.bound_port() == 0) {
        stop_requested = 1;
        server_thread.join();
        std::cerr << "minikv-bench: failed to start local server\n";
        return 1;
    }

    minikv::TcpClient client;
    std::string error;
    if (!client.connect_to("127.0.0.1", server.bound_port(), error)) {
        stop_requested = 1;
        server_thread.join();
        std::cerr << "minikv-bench: " << error << '\n';
        return 1;
    }

    std::string response;
    const auto warmup = std::min<std::size_t>(100, operations / 10);
    for (std::size_t i = 0; i < warmup; ++i) {
        if (!client.exchange("INCR benchmark", response, error)) {
            stop_requested = 1;
            client.close();
            server_thread.join();
            std::cerr << "minikv-bench: " << error << '\n';
            return 1;
        }
    }

    std::vector<double> latency_ms;
    latency_ms.reserve(operations);
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t i = 0; i < operations; ++i) {
        const auto request_start = std::chrono::steady_clock::now();
        if (!client.exchange("INCR benchmark", response, error)) {
            stop_requested = 1;
            client.close();
            server_thread.join();
            std::cerr << "minikv-bench: " << error << '\n';
            return 1;
        }
        const auto request_end = std::chrono::steady_clock::now();
        latency_ms.push_back(std::chrono::duration<double, std::milli>(
                                 request_end - request_start).count());
    }
    const auto end = std::chrono::steady_clock::now();
    client.close();
    stop_requested = 1;
    server_thread.join();
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    if (server_result != 0) {
        std::cerr << "minikv-bench: server stopped with an error\n";
        return 1;
    }

    std::sort(latency_ms.begin(), latency_ms.end());
    const auto elapsed = std::chrono::duration<double>(end - start).count();
    const auto throughput = static_cast<double>(operations) / elapsed;
    std::cout << std::fixed << std::setprecision(3)
              << "transport: localhost TCP, sequential requests\n"
              << "fsync: " << (fsync ? "on" : "off") << '\n'
              << "operations: " << operations << '\n'
              << "elapsed_seconds: " << elapsed << '\n'
              << "throughput_ops_per_second: " << throughput << '\n'
              << "latency_ms_p50: " << latency_ms[percentile_index(operations, 0.50)] << '\n'
              << "latency_ms_p95: " << latency_ms[percentile_index(operations, 0.95)] << '\n'
              << "latency_ms_p99: " << latency_ms[percentile_index(operations, 0.99)] << '\n';
    return 0;
}
