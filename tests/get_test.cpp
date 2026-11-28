#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <string>
#include <gtest/gtest.h>

#include "json.hpp"

using namespace json;
using namespace std::string_view_literals;

namespace {

// parse `text`, call get<T>() on it, and expect `expected`
template<typename T>
void expect_value(std::string_view text, const T& expected) {
    SCOPED_TRACE(testing::Message() << "input: " << std::quoted(text));
    auto doc = deserialize(text);
    ASSERT_TRUE(doc);

    auto res = doc->get<T>();
    ASSERT_TRUE(res) << "error: " << res.error();
    if constexpr (std::floating_point<T>) {
        EXPECT_DOUBLE_EQ(expected, *res);
    } else {
        EXPECT_EQ(expected, *res);
    }
}

// parse `text`, call get<T>() on it, and expect it to fail with `err`
template<typename T>
void expect_error(std::string_view text, access_error err) {
    SCOPED_TRACE(testing::Message() << "input: " << std::quoted(text));
    auto doc = deserialize(text);
    ASSERT_TRUE(doc);

    auto res = doc->get<T>();
    ASSERT_FALSE(res) << "unexpected value";
    EXPECT_EQ(err, res.error());
}

} // namespace

TEST(Access, GetBool) {
    expect_value<bool>("true"sv, true);
    expect_value<bool>("false"sv, false);

    expect_error<bool>("1"sv, access_error::type_mismatch);        // no int -> bool
    expect_error<bool>(R"("true")"sv, access_error::type_mismatch); // a string, not a literal
    expect_error<bool>("null"sv, access_error::type_mismatch);
    expect_error<bool>("[true]"sv, access_error::type_mismatch);
    expect_error<bool>(R"({"a":true})"sv, access_error::type_mismatch);
}

TEST(Access, GetIntegral) {
    expect_value<int>("42"sv, 42);
    expect_value<int>("0"sv, 0);
    expect_value<int>("-0"sv, 0);
    expect_value<std::int64_t>("-7"sv, -7);

    // full range of the requested type, not of int
    expect_value<std::int64_t>("9223372036854775807"sv, std::numeric_limits<std::int64_t>::max());
    expect_value<std::int64_t>("-9223372036854775808"sv, std::numeric_limits<std::int64_t>::min());
    expect_value<std::uint64_t>("18446744073709551615"sv, std::numeric_limits<std::uint64_t>::max());
    expect_value<std::uint8_t>("255"sv, std::uint8_t{255});
    expect_value<std::int8_t>("-128"sv, std::int8_t{-128});

    // does not fit
    expect_error<std::int64_t>("9223372036854775808"sv, access_error::out_of_range);
    expect_error<std::uint8_t>("256"sv, access_error::out_of_range);
    expect_error<std::uint8_t>("300"sv, access_error::out_of_range);
    expect_error<std::int8_t>("-129"sv, access_error::out_of_range);
    expect_error<int>("99999999999"sv, access_error::out_of_range);
    expect_error<unsigned>("-1"sv, access_error::out_of_range);    // negative into unsigned

    // a number, but not an integer
    expect_error<int>("1.5"sv, access_error::not_an_integer);
    expect_error<int>("1.0"sv, access_error::not_an_integer);
    expect_error<int>("1e3"sv, access_error::not_an_integer);
    expect_error<int>("1E3"sv, access_error::not_an_integer);
    expect_error<int>("-0.5"sv, access_error::not_an_integer);

    // not a number at all
    expect_error<int>(R"("42")"sv, access_error::type_mismatch);
    expect_error<int>("true"sv, access_error::type_mismatch);
    expect_error<int>("null"sv, access_error::type_mismatch);
    expect_error<int>("[1]"sv, access_error::type_mismatch);
    expect_error<int>(R"({"a":1})"sv, access_error::type_mismatch);
}

TEST(Access, GetFloatingPoint) {
    expect_value<double>("1.5"sv, 1.5);
    expect_value<double>("-0.25"sv, -0.25);
    expect_value<double>("1e3"sv, 1000.0);
    expect_value<double>("1E-2"sv, 0.01);
    expect_value<double>("2.5e+1"sv, 25.0);
    expect_value<double>("42"sv, 42.0);                             // integers are numbers too
    expect_value<float>("0.5"sv, 0.5f);

    {
        auto res = deserialize("-0"sv)->get<double>();
        ASSERT_TRUE(res);
        EXPECT_EQ(0.0, *res);
        EXPECT_TRUE(std::signbit(*res)) << "-0 must keep its sign";
    }

    expect_error<double>("1e999"sv, access_error::out_of_range);
    expect_error<double>("1e-999"sv, access_error::out_of_range);  // from_chars reports underflow too
    expect_error<float>("3.5e38"sv, access_error::out_of_range);   // fits double, not float

    expect_error<double>(R"("1.5")"sv, access_error::type_mismatch);
    expect_error<double>("false"sv, access_error::type_mismatch);
    expect_error<double>("null"sv, access_error::type_mismatch);
    expect_error<double>("[1.5]"sv, access_error::type_mismatch);
    expect_error<double>("{}"sv, access_error::type_mismatch);
}

TEST(Access, GetString) {
    expect_value<std::string>(R"("hi")"sv, "hi");
    expect_value<std::string>(R"("")"sv, "");
    expect_value<std::string>(R"("42")"sv, "42");                   // stays a string
    expect_value<std::string>(R"("true")"sv, "true");

    expect_error<std::string>("42"sv, access_error::type_mismatch); // no number -> string
    expect_error<std::string>("true"sv, access_error::type_mismatch);
    expect_error<std::string>("null"sv, access_error::type_mismatch);
    expect_error<std::string>(R"(["hi"])"sv, access_error::type_mismatch);
    expect_error<std::string>(R"({"a":"hi"})"sv, access_error::type_mismatch);
}

TEST(Access, GetFromConstructedValue) {
    // values built in C++, not parsed: get<T> must read back what the constructor stored
    EXPECT_EQ(42, value_t{42}.get<int>());
    EXPECT_EQ(-1, value_t{std::int64_t{-1}}.get<std::int64_t>());
    EXPECT_EQ(1.5, value_t{1.5}.get<double>());
    EXPECT_EQ(true, value_t{true}.get<bool>());
    EXPECT_EQ("s", value_t{"s"}.get<std::string>());

    EXPECT_EQ(access_error::type_mismatch, value_t{nullptr}.get<int>().error());
    EXPECT_EQ(access_error::type_mismatch, value_t{}.get<int>().error());
}

TEST(Access, GetMaelstromMessage) {
    auto doc = deserialize(
        R"({"src":"c1","dest":"n1","body":{"type":"echo","msg_id":1,"echo":"hi"}})"sv);
    ASSERT_TRUE(doc);

    const value_t* src = doc->find("src");
    ASSERT_NE(nullptr, src);
    EXPECT_EQ("c1", src->get<std::string>());

    const value_t* body = doc->find("body");
    ASSERT_NE(nullptr, body);

    const value_t* type = body->find("type");
    ASSERT_NE(nullptr, type);
    EXPECT_EQ("echo", type->get<std::string>());

    const value_t* msg_id = body->find("msg_id");
    ASSERT_NE(nullptr, msg_id);
    EXPECT_EQ(1, msg_id->get<int>());

    // wrong type requested for an existing field
    EXPECT_EQ(access_error::type_mismatch, body->get<int>().error());
    EXPECT_EQ(access_error::type_mismatch, type->get<int>().error());
}
