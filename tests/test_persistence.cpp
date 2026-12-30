#include "minikv/persistence.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

class PersistenceTest : public ::testing::Test {
protected:
    void SetUp() override {
        path_ = (std::filesystem::temp_directory_path() /
                 ("minikv-test-" + std::to_string(
                     std::hash<std::string>{}(std::to_string(
                         std::chrono::steady_clock::now().time_since_epoch().count()))) +
                  ".aof")).string();
    }

    void TearDown() override {
        std::error_code error;
        std::filesystem::remove(path_, error);
        std::filesystem::remove(path_ + ".tmp", error);
    }

    std::string path_;
};

TEST_F(PersistenceTest, ReplaysEncodedRecordsAndIgnoresIncompleteTail) {
    minikv::Persistence persistence(path_);
    std::string error;
    ASSERT_TRUE(persistence.append({"SET", "key\tname", "line\nvalue"}, error)) << error;
    {
        std::ofstream output(path_, std::ios::binary | std::ios::app);
        output << "3\t5365";
    }
    EXPECT_EQ(persistence.replay(),
              (std::vector<std::vector<std::string>>{{"SET", "key\tname", "line\nvalue"}}));
}

TEST_F(PersistenceTest, CompactionReplacesLogWithSnapshot) {
    minikv::Persistence persistence(path_);
    std::string error;
    ASSERT_TRUE(persistence.append({"SET", "stale", "value"}, error)) << error;
    ASSERT_TRUE(persistence.compact({{"SET", "current", "42"}}, error)) << error;
    EXPECT_EQ(persistence.replay(),
              (std::vector<std::vector<std::string>>{{"SET", "current", "42"}}));
}

TEST_F(PersistenceTest, RejectsCorruptCompleteRecords) {
    {
        std::ofstream output(path_, std::ios::binary);
        output << "not-a-record\n";
    }
    minikv::Persistence persistence(path_);
    EXPECT_THROW(persistence.replay(), std::runtime_error);
}

}  // namespace
