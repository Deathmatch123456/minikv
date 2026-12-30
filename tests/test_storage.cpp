#include "minikv/storage.hpp"

#include <gtest/gtest.h>

TEST(StorageTest, SupportsSetGetDeleteAndExistence) {
    minikv::Storage storage;
    EXPECT_FALSE(storage.get("missing").has_value());
    EXPECT_FALSE(storage.exists("missing"));
    storage.set("answer", "42");
    ASSERT_TRUE(storage.get("answer").has_value());
    EXPECT_EQ(*storage.get("answer"), "42");
    EXPECT_TRUE(storage.exists("answer"));
    EXPECT_TRUE(storage.del("answer"));
    EXPECT_FALSE(storage.del("answer"));
    EXPECT_FALSE(storage.exists("answer"));
}

TEST(StorageTest, KeysAreSortedAndSetReplacesValue) {
    minikv::Storage storage;
    storage.set("z", "last");
    storage.set("a", "old");
    storage.set("a", "first");
    EXPECT_EQ(storage.keys(), (std::vector<std::string>{"a", "z"}));
    EXPECT_EQ(storage.get("a"), "first");
}
