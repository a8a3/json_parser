#include <iomanip>
#include <gtest/gtest.h>

#include "json.hpp"

using namespace json;
using namespace std::string_view_literals;

namespace {

value_t parse(std::string_view text) {
    auto doc = deserialize(text);
    EXPECT_TRUE(doc) << "input: " << std::quoted(text);
    return doc ? std::move(*doc) : value_t{};
}

} // namespace

TEST(Subscript, Key) {
    struct entry { std::string_view text; std::string_view key; value_t expected; };
    const auto cases = std::to_array<entry>({
        {R"({"a":1})"sv,         "a"sv, value_t{1}},
        {R"({"a":1,"b":"s"})"sv, "b"sv, value_t{"s"}},
        {R"({"":5})"sv,          ""sv,  value_t{5}},           // empty key is valid
        {R"({"a":1,"a":2})"sv,   "a"sv, value_t{1}},           // duplicates: first wins, like find()
        {R"({"a":[1,2]})"sv,     "a"sv, value_t{array_t{1, 2}}},
        {R"({"a":{}})"sv,        "a"sv, value_t{object_t{}}},

        // missing key or not an object: the null value
        {R"({"a":1})"sv,         "x"sv, value_t{}},
        {R"({"a":1})"sv,         "A"sv, value_t{}},            // case-sensitive
        {R"({})"sv,              "a"sv, value_t{}},
        {R"({"a":{"b":1}})"sv,   "b"sv, value_t{}},            // not recursive
        {R"(["a"])"sv,           "a"sv, value_t{}},
        {R"(42)"sv,              "a"sv, value_t{}},
        {R"("a")"sv,             "a"sv, value_t{}},
        {R"(true)"sv,            "a"sv, value_t{}},
        {R"(null)"sv,            "a"sv, value_t{}},

        // an explicit null looks the same as a missing key
        {R"({"a":null})"sv,      "a"sv, value_t{}},
    });

    for (const auto& [text, key, expected] : cases) {
        const value_t doc = parse(text);
        EXPECT_EQ(expected, doc[key]) << "input: " << std::quoted(text) << " key: " << std::quoted(key);
    }
}

TEST(Subscript, Index) {
    struct entry { std::string_view text; std::size_t idx; value_t expected; };
    const auto cases = std::to_array<entry>({
        {R"([1,2,3])"sv,       0, value_t{1}},
        {R"([1,2,3])"sv,       2, value_t{3}},
        {R"(["s",true,null])"sv, 1, value_t{true}},
        {R"([[1],{}])"sv,      0, value_t{array_t{1}}},
        {R"([[1],{}])"sv,      1, value_t{object_t{}}},

        // out of range or not an array: the null value
        {R"([1,2,3])"sv,       3, value_t{}},                  // one past the end
        {R"([1,2,3])"sv,       100, value_t{}},
        {R"([])"sv,            0, value_t{}},
        {R"({"0":1})"sv,       0, value_t{}},                  // an object is not indexable
        {R"(42)"sv,            0, value_t{}},
        {R"("abc")"sv,         0, value_t{}},                  // a string is not an array of chars
        {R"(null)"sv,          0, value_t{}},
    });

    for (const auto& [text, idx, expected] : cases) {
        const value_t doc = parse(text);
        EXPECT_EQ(expected, doc[idx]) << "input: " << std::quoted(text) << " idx: " << idx;
    }
}

TEST(Subscript, LiteralZeroPicksIndex) {
    // doc[0] must pick operator[](std::size_t), not convert 0 to a null const char*
    const value_t doc = parse(R"([7])"sv);
    EXPECT_EQ(value_t{7}, doc[0]);
    EXPECT_EQ(value_t{}, doc[1]);
}

TEST(Subscript, Chained) {
    const value_t doc = parse(R"({"a":{"b":[10,{"c":"deep"}]}})"sv);

    EXPECT_EQ(value_t{10}, doc["a"]["b"][0]);
    EXPECT_EQ(value_t{"deep"}, doc["a"]["b"][1]["c"]);

    // a miss anywhere in the chain gives null and the rest of the chain is safe
    EXPECT_EQ(value_t{}, doc["x"]["b"][0]);
    EXPECT_EQ(value_t{}, doc["a"]["x"][0]);
    EXPECT_EQ(value_t{}, doc["a"]["b"][5]["c"]);
    EXPECT_EQ(value_t{}, doc["a"]["b"][0]["c"]);                // 10 is not an object
    EXPECT_EQ(value_t{}, doc[0]["a"]);                          // root is not an array
}

TEST(Subscript, ReturnsReferenceIntoDocument) {
    const value_t doc = parse(R"({"a":1,"arr":[1,2]})"sv);

    EXPECT_EQ(doc.find("a"), &doc["a"]);

    const auto& arr = std::get<array_t>(doc["arr"].payload);
    EXPECT_EQ(&arr[0], &doc["arr"][0]);
    EXPECT_EQ(&arr[1], &doc["arr"][1]);
}

TEST(Subscript, MissesShareOneNullValue) {
    const value_t doc = parse(R"({"a":[1]})"sv);
    const value_t other = parse(R"([])"sv);

    const value_t* miss = &doc["x"];
    EXPECT_EQ(miss, &doc["y"]);
    EXPECT_EQ(miss, &doc["a"][9]);
    EXPECT_EQ(miss, &other[0]);
    EXPECT_EQ(miss, &other["k"]);
    EXPECT_EQ(value_t{}, *miss);
}

TEST(Subscript, WithGet) {
    const value_t doc = parse(
        R"({"src":"c1","dest":"n1","body":{"type":"echo","msg_id":1,"echo":"hi"}})"sv);

    EXPECT_EQ("c1", doc["src"].get<std::string>());
    EXPECT_EQ("echo", doc["body"]["type"].get<std::string>());
    EXPECT_EQ(1, doc["body"]["msg_id"].get<int>());

    // a missing field reaches get<T> as null
    EXPECT_EQ(access_error::type_mismatch, doc["body"]["in_reply_to"].get<int>().error());
}
