#include "minikv/config.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

std::string temporary_path(const std::string& suffix) {
    return (std::filesystem::temp_directory_path() /
            ("minikv-config-" + std::to_string(
                std::chrono::steady_clock::now().time_since_epoch().count()) +
             suffix)).string();
}

}  // namespace

TEST(ConfigTest, LoadsConfigAndAllowsCommandLineOverrides) {
    const auto path = temporary_path(".conf");
    {
        std::ofstream file(path);
        file << "# minikv test config\n"
             << "host = 0.0.0.0\n"
             << "port = 6381\n"
             << "aof = state.aof\n"
             << "max_request_bytes = 2048\n"
             << "max_connections = 8\n"
             << "log_level = debug\n";
    }

    minikv::Config config;
    bool show_help = false;
    std::string error;
    std::vector<std::string> arguments{
        "minikv-server", "--config", path, "--port", "6382", "--max-connections", "12"};
    std::vector<char*> argv;
    for (auto& argument : arguments) {
        argv.push_back(argument.data());
    }
    ASSERT_TRUE(minikv::parse_options(static_cast<int>(argv.size()), argv.data(), config,
                                      show_help, error)) << error;
    EXPECT_EQ(config.host, "0.0.0.0");
    EXPECT_EQ(config.port, 6382);
    EXPECT_EQ(config.aof_path, "state.aof");
    EXPECT_EQ(config.max_request_bytes, 2048u);
    EXPECT_EQ(config.max_connections, 12u);
    EXPECT_EQ(config.log_level, "debug");
    EXPECT_FALSE(show_help);
    std::filesystem::remove(path);
}

TEST(ConfigTest, RejectsInvalidAndUnknownSettings) {
    const auto path = temporary_path(".conf");
    {
        std::ofstream file(path);
        file << "max_connections = 0\n";
    }
    minikv::Config config;
    std::string error;
    EXPECT_FALSE(minikv::load_config_file(path, config, error));
    EXPECT_NE(error.find("max_connections"), std::string::npos);
    std::filesystem::remove(path);

    char program[] = "minikv";
    char option[] = "--unknown";
    char* argv[] = {program, option};
    bool show_help = false;
    EXPECT_FALSE(minikv::parse_options(2, argv, config, show_help, error));
    EXPECT_NE(error.find("unknown option"), std::string::npos);
}
