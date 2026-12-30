#include "minikv/storage.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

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

TEST(StorageTest, ExpiryAndPersistenceAreReflectedByTtl) {
    minikv::Storage storage;
    storage.set("permanent", "v");
    ASSERT_TRUE(storage.set_ex("temporary", "v", 1));
    EXPECT_EQ(storage.ttl("permanent"), -1);
    EXPECT_GE(storage.ttl("temporary"), 0);
    EXPECT_TRUE(storage.persist("temporary"));
    EXPECT_EQ(storage.ttl("temporary"), -1);
    EXPECT_FALSE(storage.persist("temporary"));

    ASSERT_TRUE(storage.set_ex("expires", "v", 1));
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    EXPECT_EQ(storage.ttl("expires"), -2);
    EXPECT_FALSE(storage.exists("expires"));
}

TEST(StorageTest, RejectsNonPositiveExpiry) {
    minikv::Storage storage;
    EXPECT_FALSE(storage.set_ex("k", "v", 0));
    EXPECT_FALSE(storage.set_ex("k", "v", -1));
}
