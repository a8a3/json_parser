#include <iomanip>
#include <optional>
#include <gtest/gtest.h>

#include "json.hpp"

using namespace json;
using namespace std::string_view_literals;

TEST(Access, Find) {
    struct entry { std::string_view text; std::string_view key; std::optional<value_t> expected; };
    const auto cases = std::to_array<entry>({
        // found
        {R"({"a":1,"b":2})"sv, "b"sv, value_t{2}},
        {R"({"a":1,"b":2})"sv, "a"sv, value_t{1}},
        {R"({"":5})"sv,        ""sv,  value_t{5}},          // empty key is valid
        {R"({"a":1,"a":2})"sv, "a"sv, value_t{1}},          // duplicates: first wins
        {R"({"a":null})"sv,    "a"sv, value_t{nullptr}},    // present, holds null
        {R"({"a":[1]})"sv,     "a"sv, value_t{array_t{1}}},

        // not found
        {R"({"a":1})"sv,       "x"sv,  std::nullopt},
        {R"({"a":1})"sv,       "A"sv,  std::nullopt},       // case-sensitive
        {R"({"a":1})"sv,       "a "sv, std::nullopt},       // no trimming
        {R"({"a":1})"sv,       ""sv,   std::nullopt},
        {R"({})"sv,            "a"sv,  std::nullopt},
        {R"({"a":{"b":1}})"sv, "b"sv,  std::nullopt},       // not recursive

        // not an object
        {R"(["a"])"sv,         "a"sv,  std::nullopt},
        {R"(42)"sv,            "a"sv,  std::nullopt},
        {R"("a")"sv,           "a"sv,  std::nullopt},
        {R"(true)"sv,          "a"sv,  std::nullopt},
        {R"(null)"sv,          "a"sv,  std::nullopt},
    });

    for (const auto& [text, key, expected] : cases) {
        auto doc = deserialize(text);
        ASSERT_TRUE(doc) << "input: " << std::quoted(text);

        const value_t* found = doc->find(key);
        if (std::nullopt == expected) {
            EXPECT_EQ(nullptr, found) << "input: " << std::quoted(text) << " key: " << std::quoted(key);
        } else {
            ASSERT_NE(nullptr, found) << "input: " << std::quoted(text) << " key: " << std::quoted(key);
            EXPECT_EQ(*expected, *found) << "input: " << std::quoted(text) << " key: " << std::quoted(key);
        }
    }
}

TEST(Access, FindChained) {
    auto doc = deserialize(R"({"body":{"type":"echo","msg_id":1}})"sv);
    ASSERT_TRUE(doc);

    const value_t* body = doc->find("body");
    ASSERT_NE(nullptr, body);
    const value_t* type = body->find("type");
    ASSERT_NE(nullptr, type);
    EXPECT_EQ(value_t{"echo"}, *type);

    EXPECT_EQ(nullptr, body->find("src"));
}

TEST(Access, FindReturnsPointerIntoDocument) {
    // the result must point at the stored member, not at a copy
    const value_t doc = object_t{{"a", 1}, {"b", 2}};
    const auto& members = std::get<object_t>(doc.payload);

    EXPECT_EQ(&members[0].value, doc.find("a"));
    EXPECT_EQ(&members[1].value, doc.find("b"));
}
