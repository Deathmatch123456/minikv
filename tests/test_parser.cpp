#include "minikv/parser.hpp"

#include <gtest/gtest.h>

TEST(ParserTest, SplitsCommandsAndPreservesQuotedWhitespace) {
    const auto result = minikv::parse_command("SET greeting \"hello world\"");
    ASSERT_TRUE(result);
    ASSERT_EQ(result.tokens.size(), 3u);
    EXPECT_EQ(result.tokens[0], "SET");
    EXPECT_EQ(result.tokens[2], "hello world");
}

TEST(ParserTest, SupportsEscapedQuotesAndBackslashes) {
    const auto result = minikv::parse_command("SET key \"a\\\"b\\\\c\"");
    ASSERT_TRUE(result);
    ASSERT_EQ(result.tokens.size(), 3u);
    EXPECT_EQ(result.tokens[2], "a\"b\\c");
}

TEST(ParserTest, RejectsMalformedQuotesAndEscapes) {
    EXPECT_FALSE(minikv::parse_command("SET key \"value").operator bool());
    EXPECT_FALSE(minikv::parse_command("SET key \"value\\").operator bool());
    EXPECT_FALSE(minikv::parse_command("SET key \"a\\nb\"").operator bool());
}

TEST(ParserTest, EmptyLineHasNoTokens) {
    const auto result = minikv::parse_command(" \t ");
    ASSERT_TRUE(result);
    EXPECT_TRUE(result.tokens.empty());
}
