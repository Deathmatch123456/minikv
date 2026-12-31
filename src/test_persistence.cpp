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

TEST_F(PersistenceTest, AppendAfterRecoveringIncompleteTailStaysReadable) {
    const auto path = (std::filesystem::temp_directory_path() / "minikv_tail_test.aof").string();
    std::filesystem::remove(path);
    minikv::Persistence persistence(path);
    std::string error;
    ASSERT_TRUE(persistence.append({"SET", "a", "1"}, error));
    std::ofstream(path, std::ios::binary | std::ios::app) << "SET bro";
    ASSERT_EQ(persistence.replay().size(), 1u);
    ASSERT_TRUE(persistence.append({"SET", "b", "2"}, error));
    EXPECT_EQ(persistence.replay().size(), 2u);
    std::filesystem::remove(path);
}

TEST_F(PersistenceTest, FsyncModeSavesAndCompacts) {
    const auto path = (std::filesystem::temp_directory_path() / "minikv_fsync_test.aof").string();
    std::filesystem::remove(path);
    minikv::Persistence persistence(path, true);
    std::string error;
    ASSERT_TRUE(persistence.append({"SET", "a", "1"}, error)) << error;
    ASSERT_TRUE(persistence.append({"SET", "a", "2"}, error)) << error;
    ASSERT_TRUE(persistence.compact({{"SET", "a", "2"}}, error)) << error;
    EXPECT_EQ(persistence.replay().size(), 1u);
    std::filesystem::remove(path);
}
