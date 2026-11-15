#include <cmath>
#include <gtest/gtest.h>
#include <limits>

#include "json.hpp"

using namespace std::literals;
using namespace json;
using kind = scalar_t::kind;

using namespace std::string_view_literals;
using namespace std::string_literals;

TEST(Serialization, Basic) {
    value_t msg {object_t{
        {"src", "s1"},
        {"dest", "d1"},
        {"valid", true},
        {"last", false},
        {"body", value_t{object_t{
            {"type", "broadcast"},
            {"msg_id", 3},
            {"message", 42}
        }}},
        {"ports", array_t{8080, 8081}}
    }};
    auto expected_str = R"({"src":"s1","dest":"d1","valid":true,"last":false,"body":{"type":"broadcast","msg_id":3,"message":42},"ports":[8080,8081]})";
    auto json_str = serialize(msg);

    EXPECT_STREQ(expected_str, json_str.c_str());
}

TEST(Serialization, CornerCases) {
    {
        auto json_str = serialize(value_t{});
        EXPECT_STREQ("null", json_str.c_str());
    }

    {
        auto json_str = serialize(value_t{nullptr});
        EXPECT_STREQ("null", json_str.c_str());
    }

    {
        auto json_str = serialize(object_t{});
        EXPECT_STREQ("{}", json_str.c_str());
    }

    {
        auto json_str = serialize(array_t{});
        EXPECT_STREQ("[]", json_str.c_str());
    }

    {
        auto json_str = serialize(object_t{{"o", object_t{}}, {"a", array_t{}}});
        auto expected = R"({"o":{},"a":[]})";
        EXPECT_STREQ(expected, json_str.c_str());
    }

    {
        auto json_str = serialize(array_t{array_t{}, array_t{1}});
        auto expected = R"([[],[1]])";
        EXPECT_STREQ(expected, json_str.c_str());
    }

    {
        auto json_str = serialize(array_t{object_t{{"a",1}}, object_t{{"b",2}}});
        auto expected = R"([{"a":1},{"b":2}])";
        EXPECT_STREQ(expected, json_str.c_str());
    }
}

TEST(Serialization, LookWrongButLegal) {
     {
        // empty key
        auto json_str = serialize(object_t{{"", 1}});
        auto expected = R"({"":1})";
        EXPECT_STREQ(expected, json_str.c_str());
    }
   
    {
        // duplicates
        auto json_str = serialize(object_t{{"k", 1}, {"k", 2}});
        auto expected = R"({"k":1,"k":2})";
        EXPECT_STREQ(expected, json_str.c_str());
    }

     {
        // null as value
        auto json_str = serialize(object_t{{"a", nullptr}});
        auto expected = R"({"a":null})";
        EXPECT_STREQ(expected, json_str.c_str());
    }
 
}

TEST(Serialization, Numbers) {
    {
        auto json_str = serialize(value_t{0.5});
        auto expected = "0.5";
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{1.0});
        auto expected = "1";  // NB! value_t{1.0} == value_t{1}, correct for JSON
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{-0.0});
        auto expected = "-0";  // valid JSON value
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{1e300});
        auto expected = "1e+300";
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{NAN});
        auto expected = "null";
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{1./0.});
        auto expected = "null";
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{std::numeric_limits<int64_t>::min()});
        auto expected = "-9223372036854775808";
        EXPECT_EQ(expected, json_str);
    }
    {
        auto json_str = serialize(value_t{std::numeric_limits<int64_t>::max()});
        auto expected = "9223372036854775807";
        EXPECT_EQ(expected, json_str);
    }
}

TEST(Serialization, Escaping) {
    GTEST_SKIP() << "Escaping not implemented yet";
}