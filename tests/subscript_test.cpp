#include <iomanip>
#include <utility>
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

// ---------------------------------------------------------------------------
// writing: the non-const overloads
// ---------------------------------------------------------------------------

TEST(SubscriptWrite, Key) {
    struct entry { std::string_view start; std::string_view key; value_t val; std::string_view expected; };
    const auto cases = std::to_array<entry>({
        {R"(null)"sv,          "a"sv, value_t{1},         R"({"a":1})"sv},          // null becomes an object
        {R"({})"sv,            "a"sv, value_t{1},         R"({"a":1})"sv},
        {R"({"a":1})"sv,       "a"sv, value_t{2},         R"({"a":2})"sv},          // replaced, not appended
        {R"({"a":1})"sv,       "b"sv, value_t{"s"},       R"({"a":1,"b":"s"})"sv},  // appended at the end
        {R"({"b":1,"a":2})"sv, "c"sv, value_t{true},      R"({"b":1,"a":2,"c":true})"sv}, // order kept
        {R"({"a":1,"a":2})"sv, "a"sv, value_t{3},         R"({"a":3,"a":2})"sv},    // first match
        {R"({"a":1})"sv,       "a"sv, value_t{object_t{}}, R"({"a":{}})"sv},        // type can change
        {R"({"a":1})"sv,       "a"sv, value_t{nullptr},   R"({"a":null})"sv},
        {R"({})"sv,            ""sv,  value_t{1},         R"({"":1})"sv},           // empty key is valid
    });

    for (const auto& [start, key, val, expected] : cases) {
        value_t doc = parse(start);
        doc[key] = val;
        EXPECT_EQ(expected, serialize(doc)) << "start: " << std::quoted(start) << " key: " << std::quoted(key);
    }
}

TEST(SubscriptWrite, KeyBuildsNestedLevels) {
    value_t doc;
    doc["a"]["b"]["c"] = 1;
    EXPECT_EQ(R"({"a":{"b":{"c":1}}})", serialize(doc));

    doc["a"]["b"]["d"] = 2;                                     // existing levels are reused
    doc["a"]["x"] = "y";
    EXPECT_EQ(R"({"a":{"b":{"c":1,"d":2},"x":"y"}})", serialize(doc));

    value_t with_null = parse(R"({"a":null})"sv);
    with_null["a"]["b"] = 1;                                    // a null member becomes an object too
    EXPECT_EQ(R"({"a":{"b":1}})", serialize(with_null));
}

TEST(SubscriptWrite, KeyInsertsNull) {
    value_t doc = parse(R"({"a":1})"sv);
    const value_t& inserted = doc["new"];
    EXPECT_EQ(value_t{}, inserted);
    EXPECT_EQ(R"({"a":1,"new":null})", serialize(doc));
}

TEST(SubscriptWrite, Index) {
    struct entry { std::string_view start; std::size_t idx; value_t val; std::string_view expected; };
    const auto cases = std::to_array<entry>({
        {R"([1,2])"sv,   0, value_t{"x"},       R"(["x",2])"sv},
        {R"([1,2])"sv,   1, value_t{true},      R"([1,true])"sv},
        {R"([1])"sv,     0, value_t{array_t{}}, R"([[]])"sv},              // type can change
        {R"([1])"sv,     0, value_t{nullptr},   R"([null])"sv},
    });

    for (const auto& [start, idx, val, expected] : cases) {
        value_t doc = parse(start);
        doc[idx] = val;
        EXPECT_EQ(expected, serialize(doc)) << "start: " << std::quoted(start) << " idx: " << idx;
    }
}

TEST(SubscriptWrite, Mixed) {
    value_t doc = parse(R"({"a":[1,{"b":2}],"c":[[0]]})"sv);
    doc["a"][0] = "x";
    doc["a"][1]["b"] = 3;
    doc["a"][1]["new"] = 4;
    doc["c"][0][0] = 5;
    EXPECT_EQ(R"({"a":["x",{"b":3,"new":4}],"c":[[5]]})", serialize(doc));

    value_t arr = parse(R"([null])"sv);
    arr[0]["k"] = 1;                                            // null element becomes an object
    EXPECT_EQ(R"([{"k":1}])", serialize(arr));
}

TEST(SubscriptWrite, ArrayFromScratch) {
    // without push_back the size is fixed up front: assign an array of nulls, then fill it in
    value_t doc;
    doc["items"] = array_t{nullptr, nullptr};
    doc["items"][0]["id"] = 1;                                  // null element becomes an object
    doc["items"][0]["tags"] = array_t{"a", "b"};
    doc["items"][1]["id"] = 2;
    doc["items"][1]["tags"] = array_t{};
    EXPECT_EQ(R"({"items":[{"id":1,"tags":["a","b"]},{"id":2,"tags":[]}]})", serialize(doc));

    // the same document built in one expression
    const value_t braced = object_t{
        {"items", array_t{
            object_t{{"id", 1}, {"tags", array_t{"a", "b"}}},
            object_t{{"id", 2}, {"tags", array_t{}}},
        }},
    };
    EXPECT_EQ(doc, braced);

    // array as the root, with nested arrays
    value_t root = array_t{nullptr, array_t{nullptr}};
    root[0]["k"] = "v";
    root[1][0] = 42;
    EXPECT_EQ(R"([{"k":"v"},[42]])", serialize(root));
}

TEST(SubscriptWrite, PushBack) {
    value_t arr;                                                // null becomes an array
    arr.push_back(1);
    arr.push_back("x");
    arr.push_back(true);
    arr.push_back(nullptr);
    arr.push_back(object_t{});
    arr.push_back(array_t{});
    EXPECT_EQ(R"([1,"x",true,null,{},[]])", serialize(arr));

    value_t parsed = parse(R"([1])"sv);
    parsed.push_back(2);                                        // appends to an existing array
    EXPECT_EQ(R"([1,2])", serialize(parsed));

    value_t empty = parse(R"([])"sv);
    empty.push_back(1);
    EXPECT_EQ(R"([1])", serialize(empty));

    // returns the new element, so it can be filled in place
    value_t list;
    list.push_back(object_t{})["id"] = 7;
    EXPECT_EQ(R"([{"id":7}])", serialize(list));
    EXPECT_EQ(&std::get<array_t>(list.payload).back(), &list.push_back(1));

    // the argument is copied before the array grows, so pushing its own element is safe
    value_t self = parse(R"([{"k":"v"}])"sv);
    for (int i = 0; i < 10; ++i) {
        self.push_back(self[0]);
    }
    EXPECT_EQ(11u, std::get<array_t>(self.payload).size());
    EXPECT_EQ(value_t{"v"}, std::as_const(self)[10]["k"]);
}

TEST(SubscriptWrite, ArrayGrownFromScratch) {
    // the push_back version of ArrayFromScratch: no size needed up front
    value_t doc;
    for (int id = 1; id <= 3; ++id) {
        auto& item = doc["items"].push_back(object_t{});
        item["id"] = id;
        item["tags"].push_back("t" + std::to_string(id));
    }
    EXPECT_EQ(R"({"items":[{"id":1,"tags":["t1"]},{"id":2,"tags":["t2"]},{"id":3,"tags":["t3"]}]})",
              serialize(doc));

    // Maelstrom broadcast read_ok: the message count is only known at runtime
    value_t reply;
    reply["body"]["type"] = "read_ok";
    reply["body"]["messages"] = array_t{};                      // stays [] when nothing is stored
    for (int m : {5, 8, 13}) {
        reply["body"]["messages"].push_back(m);
    }
    EXPECT_EQ(R"({"body":{"type":"read_ok","messages":[5,8,13]}})", serialize(reply));
}

TEST(SubscriptWrite, ReturnsReferenceIntoDocument) {
    value_t doc = parse(R"({"a":1,"arr":[1,2]})"sv);
    EXPECT_EQ(doc.find("a"), &doc["a"]);

    auto& arr = std::get<array_t>(doc["arr"].payload);
    EXPECT_EQ(&arr[1], &doc["arr"][1]);
}

TEST(SubscriptWrite, ReadingNonConstDocumentInserts) {
    // the non-const overload is picked for a non-const document, even when only reading
    value_t doc = parse(R"({"a":1})"sv);
    EXPECT_EQ(access_error::type_mismatch, doc["x"].get<int>().error());
    EXPECT_EQ(R"({"a":1,"x":null})", serialize(doc));

    // reading through a const reference does not
    value_t other = parse(R"({"a":1})"sv);
    EXPECT_EQ(access_error::type_mismatch, std::as_const(other)["x"].get<int>().error());
    EXPECT_EQ(R"({"a":1})", serialize(other));
}

TEST(SubscriptWrite, BuildMaelstromReply) {
    const value_t request = parse(
        R"({"src":"c1","dest":"n1","body":{"type":"echo","msg_id":1,"echo":"hi"}})"sv);

    value_t reply;
    reply["src"] = request["dest"];
    reply["dest"] = request["src"];
    reply["body"]["type"] = "echo_ok";
    reply["body"]["in_reply_to"] = request["body"]["msg_id"];
    reply["body"]["echo"] = request["body"]["echo"];

    EXPECT_EQ(R"({"src":"n1","dest":"c1","body":{"type":"echo_ok","in_reply_to":1,"echo":"hi"}})",
              serialize(reply));
}

// abort() runs in release builds too, so these do not depend on NDEBUG
TEST(SubscriptWriteDeathTest, KeyOnWrongType) {
    value_t number{42};
    EXPECT_DEATH(number["a"] = 1, "");
    value_t str{"s"};
    EXPECT_DEATH(str["a"] = 1, "");
    value_t boolean{true};
    EXPECT_DEATH(boolean["a"] = 1, "");
    value_t arr = parse(R"([1])"sv);
    EXPECT_DEATH(arr["a"] = 1, "");
}

TEST(SubscriptWriteDeathTest, IndexOnWrongTypeOrOutOfRange) {
    value_t arr = parse(R"([1,2])"sv);
    EXPECT_DEATH(arr[2] = 1, "");                               // one past the end
    value_t empty = parse(R"([])"sv);
    EXPECT_DEATH(empty[0] = 1, "");
    value_t obj = parse(R"({"0":1})"sv);
    EXPECT_DEATH(obj[0] = 1, "");                               // an object is not indexable
    value_t null_value;
    EXPECT_DEATH(null_value[0] = 1, "");                        // null does not become an array
}

TEST(SubscriptWriteDeathTest, PushBackOnWrongType) {
    value_t number{42};
    EXPECT_DEATH(number.push_back(1), "");
    value_t str{"s"};
    EXPECT_DEATH(str.push_back(1), "");
    value_t boolean{false};
    EXPECT_DEATH(boolean.push_back(1), "");
    value_t obj = parse(R"({})"sv);
    EXPECT_DEATH(obj.push_back(1), "");                         // an empty object is still an object
}
