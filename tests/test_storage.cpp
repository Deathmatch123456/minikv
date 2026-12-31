#include "minikv/storage.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <limits>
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
    EXPECT_FALSE(storage.set_ex("k", "v", std::numeric_limits<std::int64_t>::max()));
}

TEST(StorageTest, IncrementsAndDecrementsIntegerStrings) {
    minikv::Storage storage;
    EXPECT_EQ(storage.increment("counter", 1), 1);
    EXPECT_EQ(storage.increment("counter", 1), 2);
    EXPECT_EQ(storage.increment("counter", -1), 1);
    storage.set("counter", "not-a-number");
    EXPECT_FALSE(storage.increment("counter", 1).has_value());
}

TEST(StorageTest, SupportsListsWithRedisStylePushAndInclusiveRanges) {
    minikv::Storage storage;
    ASSERT_EQ(storage.push_left("items", {"a", "b"}), 2u);
    ASSERT_EQ(storage.push_right("items", {"c"}), 3u);
    EXPECT_EQ(storage.list_range("items", 0, -1),
              (std::vector<std::string>{"b", "a", "c"}));
    EXPECT_EQ(storage.list_range("items", -2, -1),
              (std::vector<std::string>{"a", "c"}));
    EXPECT_EQ(storage.pop_left("items"), "b");
    EXPECT_EQ(storage.pop_left("items"), "a");
    EXPECT_EQ(storage.pop_left("items"), "c");
    EXPECT_FALSE(storage.type_of("items").has_value());
}

TEST(StorageTest, SupportsHashesAndDeletesEmptyHashKeys) {
    minikv::Storage storage;
    EXPECT_EQ(storage.hash_set("user", "name", "Ada"), true);
    EXPECT_EQ(storage.hash_set("user", "name", "Grace"), false);
    EXPECT_EQ(storage.hash_get("user", "name"), "Grace");
    EXPECT_EQ(storage.hash_delete("user", "name"), true);
    EXPECT_FALSE(storage.type_of("user").has_value());
}

TEST(StorageTest, RejectsOperationsAgainstWrongDataType) {
    minikv::Storage storage;
    storage.set("key", "value");
    EXPECT_FALSE(storage.push_right("key", {"x"}).has_value());
    EXPECT_FALSE(storage.hash_set("key", "field", "x").has_value());
}
