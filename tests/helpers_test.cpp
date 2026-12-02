#include <cmath>
#include <iomanip>
#include <string>
#include <vector>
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

TEST(Helpers, TypeChecks) {
    // one row per JSON type: exactly one is_*() must be true
    struct entry { std::string_view text; bool null, boolean, number, string, object, array; };
    const auto cases = std::to_array<entry>({
        //                     null   bool   num    str    obj    arr
        {R"(null)"sv,          true,  false, false, false, false, false},
        {R"(true)"sv,          false, true,  false, false, false, false},
        {R"(false)"sv,         false, true,  false, false, false, false},
        {R"(0)"sv,             false, false, true,  false, false, false},
        {R"(-1.5e3)"sv,        false, false, true,  false, false, false},
        {R"("s")"sv,           false, false, false, true,  false, false},
        {R"("")"sv,            false, false, false, true,  false, false},
        {R"("null")"sv,        false, false, false, true,  false, false},  // text, not the literal
        {R"("42")"sv,          false, false, false, true,  false, false},
        {R"({})"sv,            false, false, false, false, true,  false},
        {R"({"a":1})"sv,       false, false, false, false, true,  false},
        {R"([])"sv,            false, false, false, false, false, true},
        {R"([null])"sv,        false, false, false, false, false, true},
    });

    for (const auto& c : cases) {
        const value_t v = parse(c.text);
        SCOPED_TRACE(testing::Message() << "input: " << std::quoted(c.text));
        EXPECT_EQ(c.null,    v.is_null());
        EXPECT_EQ(c.boolean, v.is_bool());
        EXPECT_EQ(c.number,  v.is_number());
        EXPECT_EQ(c.string,  v.is_string());
        EXPECT_EQ(c.object,  v.is_object());
        EXPECT_EQ(c.array,   v.is_array());
    }
}

TEST(Helpers, TypeChecksOnConstructedValues) {
    EXPECT_TRUE(value_t{}.is_null());                           // default is null
    EXPECT_TRUE(value_t{nullptr}.is_null());
    EXPECT_TRUE(value_t{std::nan("")}.is_null());              // NaN is stored as null
    EXPECT_TRUE(value_t{true}.is_bool());
    EXPECT_TRUE(value_t{42}.is_number());
    EXPECT_TRUE(value_t{1.5}.is_number());
    EXPECT_TRUE(value_t{"s"}.is_string());
    EXPECT_TRUE(value_t{object_t{}}.is_object());
    EXPECT_TRUE(value_t{array_t{}}.is_array());
}

TEST(Helpers, TypeChecksFollowWrites) {
    value_t v;
    EXPECT_TRUE(v.is_null());
    v["a"] = 1;
    EXPECT_TRUE(v.is_object());
    EXPECT_TRUE(v["a"].is_number());

    value_t arr;
    arr.push_back(1);
    EXPECT_TRUE(arr.is_array());

    v["a"] = "now a string";                                    // a member can change type
    EXPECT_TRUE(v["a"].is_string());
}

TEST(Helpers, Size) {
    struct entry { std::string_view text; std::size_t size; };
    const auto cases = std::to_array<entry>({
        {R"([])"sv,               0},
        {R"([1,2,3])"sv,          3},
        {R"([[1,2],[3]])"sv,      2},                           // top level only
        {R"({})"sv,               0},
        {R"({"a":1,"b":2})"sv,    2},
        {R"({"a":1,"a":2})"sv,    2},                           // duplicate keys are both counted
        {R"({"a":{"b":1,"c":2}})"sv, 1},
        // not a container: 0
        {R"(null)"sv,             0},
        {R"(true)"sv,             0},
        {R"(12345)"sv,            0},
        {R"("abc")"sv,            0},                           // not the string length
    });

    for (const auto& [text, size] : cases) {
        EXPECT_EQ(size, parse(text).size()) << "input: " << std::quoted(text);
    }
}

TEST(Helpers, SizeFollowsWrites) {
    value_t v;
    EXPECT_EQ(0u, v.size());
    v["a"] = 1;
    v["b"] = 2;
    v["a"] = 3;                                                 // replaced, not added
    EXPECT_EQ(2u, v.size());

    value_t arr;
    for (int i = 0; i < 5; ++i) arr.push_back(i);
    EXPECT_EQ(5u, arr.size());
}

TEST(Helpers, AsArray) {
    const value_t doc = parse(R"([1,"x",true,null])"sv);
    const auto elements = doc.as_array();
    ASSERT_EQ(4u, elements.size());
    EXPECT_EQ(value_t{1}, elements[0]);
    EXPECT_EQ(value_t{"x"}, elements[1]);
    EXPECT_EQ(value_t{true}, elements[2]);
    EXPECT_EQ(value_t{}, elements[3]);

    // a view, not a copy: same addresses as the stored elements
    EXPECT_EQ(&doc[0], &elements[0]);

    // range-for and get<T>
    const value_t numbers = parse(R"([5,8,13])"sv);
    std::vector<int> seen;
    for (const auto& e : numbers.as_array()) {
        seen.push_back(e.get<int>().value_or(-1));
    }
    EXPECT_EQ((std::vector<int>{5, 8, 13}), seen);
}

TEST(Helpers, AsObject) {
    const value_t doc = parse(R"({"b":1,"a":"x","b":2})"sv);
    const auto members = doc.as_object();
    ASSERT_EQ(3u, members.size());

    // range-for with structured bindings; insertion order and duplicates kept
    std::vector<std::string> keys;
    for (const auto& [key, val] : members) {
        keys.push_back(key);
    }
    EXPECT_EQ((std::vector<std::string>{"b", "a", "b"}), keys);
    EXPECT_EQ(value_t{2}, members[2].value);

    EXPECT_EQ(doc.find("a"), &members[1].value);                // a view, not a copy
}

TEST(Helpers, AsArrayAsObjectOnWrongType) {
    // the wrong type gives an empty span: a range-for runs zero times
    const auto texts = std::to_array({R"(null)"sv, R"(1)"sv, R"("s")"sv, R"(true)"sv});
    for (auto text : texts) {
        const value_t v = parse(text);
        EXPECT_TRUE(v.as_array().empty()) << "input: " << std::quoted(text);
        EXPECT_TRUE(v.as_object().empty()) << "input: " << std::quoted(text);
    }

    EXPECT_TRUE(parse(R"({"a":1})"sv).as_array().empty());     // object is not an array
    EXPECT_TRUE(parse(R"([1])"sv).as_object().empty());        // array is not an object

    // empty and wrong type look the same through the span; is_*() tells them apart
    const value_t empty_arr = parse(R"([])"sv);
    const value_t number = parse(R"(1)"sv);
    EXPECT_TRUE(empty_arr.as_array().empty());
    EXPECT_TRUE(number.as_array().empty());
    EXPECT_TRUE(empty_arr.is_array());
    EXPECT_FALSE(number.is_array());
}

TEST(Helpers, MaelstromBroadcastRead) {
    const value_t msg = parse(
        R"({"src":"n2","dest":"n1","body":{"type":"read_ok","messages":[1,2,3],"in_reply_to":4}})"sv);

    const auto& body = msg["body"];
    ASSERT_TRUE(body.is_object());
    ASSERT_TRUE(body["messages"].is_array());
    EXPECT_EQ(3u, body["messages"].size());

    int sum = 0;
    for (const auto& m : body["messages"].as_array()) {
        sum += m.get<int>().value_or(0);
    }
    EXPECT_EQ(6, sum);

    EXPECT_TRUE(body["missing"].is_null());                     // a miss reads as null
}
