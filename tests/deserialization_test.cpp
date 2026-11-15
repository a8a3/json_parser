#include <cmath>
#include <iomanip>
#include <gtest/gtest.h>

#include "json.hpp"

using namespace std::literals;
using namespace json;
using kind = scalar_t::kind;

using namespace std::string_view_literals;
using namespace std::string_literals;

TEST(Deserialization, Literals) {
    {
        struct entry{std::string_view text; value_t err;};
        auto cases = std::to_array<entry>({
            entry{"true"sv, scalar_t{"true", kind::boolean}},
            entry{"false"sv, scalar_t{"false", kind::boolean}},
            entry{" true"sv, scalar_t{"true", kind::boolean}},
            entry{"true "sv, scalar_t{"true", kind::boolean}},
            entry{"null"sv, scalar_t{"", kind::null}}
        });

        for (size_t i{}; i < cases.size(); ++i) {
            auto res = deserialize(cases[i].text);
            ASSERT_TRUE(res) << "Test set: " << i << " failed";
            EXPECT_EQ(cases[i].err, res.value()) << "Test set: " << i << " failed";
        }
    }

    {
        struct entry{ std::string_view text; parse_error err;};
        auto cases = std::to_array<entry>({
            entry{""sv, parse_error::empty_input},
            entry{" "sv, parse_error::empty_input},
            entry{"true,"sv, parse_error::extra_text_after_value},
            entry{"true1"sv, parse_error::unsupported_literal},
            entry{"falsee"sv, parse_error::unsupported_literal},
            entry{"true false"sv, parse_error::extra_text_after_value},
            entry{"unsupported"sv, parse_error::unexpected_character},
        });
        for (size_t i{}; i < cases.size(); ++i) {
            auto res = deserialize(cases[i].text);
            ASSERT_FALSE(res);
            EXPECT_EQ(res.error(), cases[i].err) << "Test set " << i << " failed";
        }
    }

    {
        std::string_view empty;
        auto res = deserialize(empty);
        ASSERT_FALSE(res);
        EXPECT_EQ(res.error(), parse_error::empty_input);
    }
}

TEST(Deserialization, Numbers) {
    struct valid_entry { std::string_view text; value_t expected; };
    const auto valid = std::to_array<valid_entry>({
        {"0"sv,                    scalar_t{"0", kind::number}},
        {"-0"sv,                   scalar_t{"-0", kind::number}},
        {"42"sv,                   scalar_t{"42", kind::number}},
        {"-17"sv,                  scalar_t{"-17", kind::number}},
        {"3.14"sv,                 scalar_t{"3.14", kind::number}},
        {"-0.5"sv,                 scalar_t{"-0.5", kind::number}},
        {"1e3"sv,                  scalar_t{"1e3", kind::number}},
        {"1E3"sv,                  scalar_t{"1E3", kind::number}},
        {"1e+3"sv,                 scalar_t{"1e+3", kind::number}},   // text kept exactly
        {"2.5e-8"sv,               scalar_t{"2.5e-8", kind::number}},
        {"10"sv,                   scalar_t{"10", kind::number}},     // 0 inside is fine
        {"12345678901234567890"sv, scalar_t{"12345678901234567890", kind::number}}, // > int64
        {"  42  "sv,               scalar_t{"42", kind::number}},
    });
    for (const auto& c : valid) {
        auto res = deserialize(c.text);
        ASSERT_TRUE(res) << "input: \"" << c.text << "\"";
        EXPECT_EQ(c.expected, *res) << "input: \"" << c.text << "\"";
    }

    struct invalid_entry { std::string_view text; parse_error err; };
    const auto invalid = std::to_array<invalid_entry>({
        // a required part has no digits -> parse_number itself fails
        {"-"sv,      parse_error::invalid_number},
        {"-a"sv,     parse_error::invalid_number},
        {"- 1"sv,    parse_error::invalid_number},
        {"-.5"sv,    parse_error::invalid_number},
        {"1."sv,     parse_error::invalid_number},
        {"1.e3"sv,   parse_error::invalid_number},
        {"1e"sv,     parse_error::invalid_number},
        {"1e+"sv,    parse_error::invalid_number},

        // a valid number, then something that can't follow it -> top level fails
        {"01"sv,     parse_error::extra_text_after_value},   // "0", then "1"
        {"-01"sv,    parse_error::extra_text_after_value},
        {"0x1F"sv,   parse_error::extra_text_after_value},   // "0", then "x1F"
        {"1-2"sv,    parse_error::extra_text_after_value},   // "1", then "-2"
        {"1.2.3"sv,  parse_error::extra_text_after_value},   // "1.2", then ".3"
        {"1e2e3"sv,  parse_error::extra_text_after_value},   // "1e2", then "e3"
        {"12abc"sv,  parse_error::extra_text_after_value},
        {"1 2"sv,    parse_error::extra_text_after_value},

        // never reaches parse_number: parse_value doesn't dispatch on these
        {"+1"sv,       parse_error::unexpected_character},
        {".5"sv,       parse_error::unexpected_character},
        {"NaN"sv,      parse_error::unexpected_character},
        {"Infinity"sv, parse_error::unexpected_character},
    });
    for (const auto& c : invalid) {
        auto res = deserialize(c.text);
        ASSERT_FALSE(res) << "input: " << std::quoted(c.text);
        EXPECT_EQ(c.err, res.error()) << "input: " << std::quoted(c.text);
    }
}

TEST(Deserialization, Strings) {
    struct valid_entry { std::string_view text; value_t expected; };
    const auto valid = std::to_array<valid_entry>({
        {R"("")"sv,           scalar_t{"", kind::string}},           // empty string
        {R"("hello")"sv,      scalar_t{"hello", kind::string}},
        {R"("a b")"sv,        scalar_t{"a b", kind::string}},        // space inside
        {R"("  x  ")"sv,      scalar_t{"  x  ", kind::string}},      // spaces inside are kept
        {R"(" ")"sv,          scalar_t{" ", kind::string}},
        {R"(  "x"  )"sv,      scalar_t{"x", kind::string}},          // spaces outside are skipped
        {"\"caf\xc3\xa9\""sv, scalar_t{"caf\xc3\xa9", kind::string}},       // UTF-8: café
        {"\"\xf0\x9f\x98\x80\""sv, scalar_t{"\xf0\x9f\x98\x80", kind::string}}, // 4-byte UTF-8 emoji
        {R"("true")"sv,       scalar_t{"true", kind::string}},       // a string, not a boolean
        {R"("123")"sv,        scalar_t{"123", kind::string}},        // a string, not a number
        {R"("null")"sv,       scalar_t{"null", kind::string}},       // a string, not null
        {R"("{[,:]}")"sv,     scalar_t{"{[,:]}", kind::string}},     // JSON punctuation inside
        {R"("it's")"sv,       scalar_t{"it's", kind::string}},       // single quote inside
        {"\"a\x7f" "b\""sv,   scalar_t{"a\x7f" "b", kind::string}},  // DEL (0x7F) is allowed raw
    });
    for (const auto& c : valid) {
        auto res = deserialize(c.text);
        ASSERT_TRUE(res) << "input: " << std::quoted(c.text);
        EXPECT_EQ(c.expected, *res) << "input: " << std::quoted(c.text);
    }

    struct invalid_entry { std::string_view text; parse_error err; };
    const auto invalid = std::to_array<invalid_entry>({
        // no closing quote
        {R"("abc)"sv,      parse_error::unterminated_string},
        {R"(")"sv,         parse_error::unterminated_string},

        // raw control characters (below 0x20) must be escaped
        {"\"a\nb\""sv,     parse_error::unsupported_symbol},   // real newline
        {"\"a\tb\""sv,     parse_error::unsupported_symbol},   // real tab
        {"\"a\rb\""sv,     parse_error::unsupported_symbol},   // real carriage return
        {"\"a\0b\""sv,     parse_error::unsupported_symbol},   // NUL byte inside
        {"\"\x1f\""sv,     parse_error::unsupported_symbol},   // 0x1F, just below space

        // escapes are not supported yet (step 3b)
        {R"("a\nb")"sv,    parse_error::unsupported_escape},   // backslash + n
        {R"("\"")"sv,      parse_error::unsupported_escape},
        {R"("\u0041")"sv,  parse_error::unsupported_escape},
        {R"("abc\")"sv,    parse_error::unsupported_escape},   // backslash right before the end

        // a complete string, then something else
        {R"("a" "b")"sv,   parse_error::extra_text_after_value},
        {R"("a"b)"sv,      parse_error::extra_text_after_value},
        {R"("a""b")"sv,    parse_error::extra_text_after_value},

        // single quotes don't start a string
        {R"('x')"sv,       parse_error::unexpected_character},
    });
    for (const auto& c : invalid) {
        auto res = deserialize(c.text);
        ASSERT_FALSE(res) << "input: " << std::quoted(c.text);
        EXPECT_EQ(c.err, res.error()) << "input: " << std::quoted(c.text);
    }

    // no '\0' after the input: catches reads past the end (run under ASan)
    const char raw[] = {'"', 'a', 'b', 'c'};
    auto res = deserialize(std::string_view{raw, sizeof raw});
    ASSERT_FALSE(res);
    EXPECT_EQ(parse_error::unterminated_string, res.error());
}

TEST(Deserialization, Arrays) {
    struct valid_entry { std::string_view text; array_t expected; };
    const auto valid = std::to_array<valid_entry>({
        {R"([])"sv,  array_t{}},
        {R"([ ])"sv, array_t{}},
        {R"([1])"sv, array_t{scalar_t{"1", kind::number}}},
        {R"([1,2,3])"sv, array_t{scalar_t{"1", kind::number}, scalar_t{"2", kind::number}, scalar_t{"3", kind::number}}},
        {R"([ 1 , 2 ])"sv, array_t{scalar_t{"1", kind::number}, scalar_t{"2", kind::number}}},
        {R"(["a","b"])"sv, array_t{scalar_t{"a", kind::string}, scalar_t{"b", kind::string}}},

        // mixed kinds
        {R"([true,null,-1.5,"x"])"sv, array_t{scalar_t{"true", kind::boolean}, scalar_t{"", kind::null}, scalar_t{"-1.5", kind::number}, scalar_t{"x", kind::string}}},

        // nesting
        {R"([[]])"sv, array_t{array_t{}}},
        {R"([[1],[2,[3]]])"sv, array_t{array_t{scalar_t{"1", kind::number}}, array_t{scalar_t{"2", kind::number}, array_t{scalar_t{"3", kind::number}}}}},

        // newlines between elements
        {"[\n 1 ,\n 2\n]"sv, array_t{scalar_t{"1", kind::number}, scalar_t{"2", kind::number}}}
    });

    for (const auto& [text, expected]: valid) {
        auto res = deserialize(text);
        ASSERT_TRUE(res) << "input: " << std::quoted(text);
        EXPECT_EQ(expected, *res) << "input: " << std::quoted(text);
    }

    struct invalid_entry { std::string_view text; parse_error err; };
    const auto invalid = std::to_array<invalid_entry>({
        {R"([)"sv,      parse_error::unexpected_end},
        {R"([1)"sv,     parse_error::unterminated_array},
        {R"([1,)"sv,    parse_error::unexpected_end},
        {R"([1,])"sv,   parse_error::unexpected_character},
        {R"([,1])"sv,   parse_error::unexpected_character},
        {R"([1,,2])"sv, parse_error::unexpected_character},
        {R"([1 2])"sv,  parse_error::malformed_array},
        {R"([1;2])"sv,  parse_error::malformed_array},
        {R"([1]])"sv,   parse_error::extra_text_after_value},
        {R"(])"sv,      parse_error::unexpected_character}
    });

    for (const auto& c : invalid) {
        auto res = deserialize(c.text);
        ASSERT_FALSE(res) << "input: " << std::quoted(c.text);
        EXPECT_EQ(c.err, res.error()) << "input: " << std::quoted(c.text);
    }
}

TEST(Deserialization, DepthControl) {
    auto nested = [] (std::size_t k) -> std::string {
        std::string res(k, '[');
        res += '1';
        res += std::string(k, ']');
        return res;
    };

    auto accepted = deserialize(nested(511));
    ASSERT_TRUE(accepted);

    auto too_deep = deserialize(nested(512));
    ASSERT_FALSE(too_deep);
    EXPECT_EQ(too_deep.error(), parse_error::too_deep);

    EXPECT_EQ(deserialize(std::string(1'000'000, '[')).error(), parse_error::too_deep);
}

TEST(Deserialization, Objects) {
    struct valid_entry { std::string_view text; object_t expected; };
    const auto valid = std::to_array<valid_entry>({
        {R"({})"sv, object_t{}},
        {R"({ })"sv, object_t{}},
        {R"({"a":1})"sv, object_t{{member_t{"a", scalar_t{"1", kind::number}}}}},
        {R"({"a":1,"b":2})"sv, object_t{{member_t{"a", scalar_t{"1", kind::number}}},{member_t{"b", scalar_t{"2", kind::number}}}}},
        {R"({ "a" : 1 , "b" : 2 })"sv, object_t{{member_t{"a", scalar_t{"1", kind::number}}},{member_t{"b", scalar_t{"2", kind::number}}}}},
        {R"({"a":[1,2]})"sv, object_t{member_t{"a", array_t{scalar_t{"1", kind::number}, scalar_t{"2", kind::number}}}}},
        {R"({"a":{"b":{}}})"sv, object_t{member_t{"a", object_t{member_t{"b", object_t{}}}}}},
        {R"({"a":1,"a":2})"sv, object_t{{member_t{"a", scalar_t{"1", kind::number}}},{member_t{"a", scalar_t{"2", kind::number}}}}},
        {R"({"":1})"sv, object_t{member_t{"", scalar_t{"1", kind::number}}}},
        {R"({"a:b":1})"sv, object_t{member_t{"a:b", scalar_t{"1", kind::number}}}},
        {R"({"a,b":1})"sv, object_t{member_t{"a,b", scalar_t{"1", kind::number}}}}
    });

    for (const auto& [text, expected]: valid) {
        auto res = deserialize(text);
        ASSERT_TRUE(res) << "input: " << std::quoted(text);
        EXPECT_EQ(expected, *res) << "input: " << std::quoted(text);
    }

    struct invalid_entry { std::string_view text; parse_error err; };
    const auto invalid = std::to_array<invalid_entry>({
        {R"({)"sv, parse_error::unexpected_end},
        {R"({"a":1)"sv, parse_error::unterminated_object},
        {R"({"a")"sv, parse_error::unexpected_end},
        {R"({"a":)"sv, parse_error::unexpected_end},
        {R"({"a" 1})"sv, parse_error::missing_colon},
        {R"({"a":1,)"sv, parse_error::unexpected_end},
        {R"({"a":1,})"sv, parse_error::malformed_key},
        {R"({a:1})"sv, parse_error::malformed_key},
        {R"({1:2})"sv, parse_error::malformed_key},
        {R"({,})"sv, parse_error::malformed_key},
        {R"({"a":1 "b":2})"sv, parse_error::unexpected_character},
        {R"({"a":1}})"sv, parse_error::extra_text_after_value},
        {R"({"a":tru})"sv, parse_error::unsupported_literal}
    });

    for (const auto& c : invalid) {
        auto res = deserialize(c.text);
        ASSERT_FALSE(res) << "input: " << std::quoted(c.text);
        EXPECT_EQ(c.err, res.error()) << "input: " << std::quoted(c.text);
    }
} 

TEST(RoundTripTest, Json) {
    auto text = R"({"src":"c1","dest":"n1","body":{"type":"echo","msg_id":1,"echo":"hi"}})"sv;
    auto parsed = deserialize(text);
    ASSERT_TRUE(parsed);
    EXPECT_EQ(text, serialize(*parsed));
}
