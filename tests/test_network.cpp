#include "minikv/network.hpp"
#include "minikv/persistence.hpp"
#include "minikv/processor.hpp"
#include "minikv/storage.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <thread>

TEST(NetworkIntegrationTest, ServesCommandsToConcurrentClients) {
    const auto path = (std::filesystem::temp_directory_path() /
                       ("minikv-network-" + std::to_string(
                           std::chrono::steady_clock::now().time_since_epoch().count()) +
                        ".aof")).string();
    minikv::Storage storage;
    minikv::Persistence persistence(path);
    minikv::CommandProcessor processor(storage, persistence, "secret");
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
        EXPECT_EQ(server_result, 0);
        FAIL() << "TCP server did not bind";
    }

    std::string error;
    minikv::TcpClient first_client;
    const bool connected = first_client.connect_to("127.0.0.1", server.bound_port(), error);
    EXPECT_TRUE(connected) << error;
    std::string response;
    if (connected) {
        const bool noauth = first_client.exchange("SET shared hello", response, error);
        EXPECT_TRUE(noauth) << error;
        if (noauth) {
            EXPECT_EQ(response, "(error) NOAUTH authentication required\n");
        }
        const bool auth_ok = first_client.exchange("AUTH secret", response, error);
        EXPECT_TRUE(auth_ok) << error;
        if (auth_ok) {
            EXPECT_EQ(response, "OK\n");
        }
        const bool set_ok = auth_ok && first_client.exchange("SET shared hello", response, error);
        EXPECT_TRUE(set_ok) << error;
        if (set_ok) {
            EXPECT_EQ(response, "OK\n");
            const bool get_ok = first_client.exchange("GET shared", response, error);
            EXPECT_TRUE(get_ok) << error;
            if (get_ok) {
                EXPECT_EQ(response, "hello\n");
            }
        }
    }

    std::string client_errors[2];
    std::thread writers[2];
    for (int client_index = 0; client_index < 2; ++client_index) {
        writers[client_index] = std::thread([&, client_index] {
            minikv::TcpClient client;
            if (!client.connect_to("127.0.0.1", server.bound_port(), client_errors[client_index])) {
                return;
            }
            std::string reply;
            if (!client.exchange("AUTH secret", reply, client_errors[client_index])) {
                return;
            }
            for (int i = 0; i < 20; ++i) {
                if (!client.exchange("INCR concurrent", reply, client_errors[client_index])) {
                    return;
                }
            }
        });
    }
    for (auto& writer : writers) {
        writer.join();
    }
    EXPECT_TRUE(client_errors[0].empty()) << client_errors[0];
    EXPECT_TRUE(client_errors[1].empty()) << client_errors[1];
    if (connected) {
        const bool get_ok = first_client.exchange("GET concurrent", response, error);
        EXPECT_TRUE(get_ok) << error;
        if (get_ok) {
            EXPECT_EQ(response, "40\n");
        }
        const bool info_ok = first_client.exchange("INFO", response, error);
        EXPECT_TRUE(info_ok) << error;
        if (info_ok) {
            EXPECT_NE(response.find("version: 0.1.0\n"), std::string::npos);
            EXPECT_NE(response.find("keys: 2\n"), std::string::npos);
            EXPECT_NE(response.find("append_only_log: " + path + "\n"), std::string::npos);
        }
    }

    first_client.close();
    stop_requested = 1;
    server_thread.join();
    EXPECT_EQ(server_result, 0);
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}

TEST(NetworkIntegrationTest, EnforcesConnectionAndRequestLimits) {
    const auto path = (std::filesystem::temp_directory_path() /
                       ("minikv-limits-" + std::to_string(
                           std::chrono::steady_clock::now().time_since_epoch().count()) +
                        ".aof")).string();
    minikv::Storage storage;
    minikv::Persistence persistence(path);
    minikv::CommandProcessor processor(storage, persistence, "secret");
    minikv::TcpServer server;
    volatile std::sig_atomic_t stop_requested = 0;
    int server_result = -1;
    std::thread server_thread([&] {
        server_result = server.run("127.0.0.1", 0, processor, stop_requested, 16, 1);
    });

    for (int attempt = 0; attempt < 100 && server.bound_port() == 0; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (server.bound_port() == 0) {
        stop_requested = 1;
        server_thread.join();
        EXPECT_EQ(server_result, 0);
        FAIL() << "TCP server did not bind";
    }

    std::string error;
    minikv::TcpClient first;
    const bool first_connected = first.connect_to("127.0.0.1", server.bound_port(), error);
    EXPECT_TRUE(first_connected) << error;
    minikv::TcpClient excess;
    const bool excess_connected = excess.connect_to("127.0.0.1", server.bound_port(), error);
    EXPECT_TRUE(excess_connected) << error;
    std::string response;
    if (excess_connected) {
        const bool request_ok = excess.exchange("GET key", response, error);
        EXPECT_TRUE(request_ok) << error;
        if (request_ok) {
            EXPECT_EQ(response, "(error) maximum connections reached\n");
        }
    }
    if (first_connected) {
        const bool auth_ok = first.exchange("AUTH secret", response, error);
        EXPECT_TRUE(auth_ok) << error;
        if (auth_ok) {
            EXPECT_EQ(response, "OK\n");
        }
        const bool oversized_ok = first.exchange("12345678901234567", response, error);
        EXPECT_TRUE(oversized_ok) << error;
        if (oversized_ok) {
            EXPECT_EQ(response, "(error) request exceeds maximum size\n");
        }
    }

    first.close();
    excess.close();
    stop_requested = 1;
    server_thread.join();
    EXPECT_EQ(server_result, 0);
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
}
