#include <gtest/gtest.h>

#include <string_view>

#include "json.hpp"

using namespace std::literals;
using namespace json;
using kind = scalar_t::kind;

using namespace std::string_view_literals;
using namespace std::string_literals;

TEST(Basic, ScalarComparisonTest) {
    // kind is different
    EXPECT_NE((scalar_t{"true", kind::boolean}), (scalar_t{"true", kind::string}));
    EXPECT_NE((scalar_t{"42", kind::string}),    (scalar_t{"42", kind::number}));

    // payload is different
    EXPECT_NE((scalar_t{"true", kind::boolean}), (scalar_t{"false", kind::boolean}));
    EXPECT_NE((scalar_t{"42", kind::number}),    (scalar_t{"43", kind::number}));

    // same payload and kind
    EXPECT_EQ((scalar_t{"42", kind::number}),    (scalar_t{"42", kind::number}));
    EXPECT_EQ((scalar_t{"true", kind::boolean}), (scalar_t{"true", kind::boolean}));
}

TEST(Basic, ValueComparisonTest) {
    EXPECT_NE(value_t{scalar_t{}}, value_t{object_t{}});
    EXPECT_NE(value_t{object_t{}}, value_t{array_t{}});

    EXPECT_EQ(value_t{}, value_t{});
    EXPECT_EQ(value_t{scalar_t{}}, value_t{scalar_t{}});
    EXPECT_EQ((value_t{scalar_t{"42", kind::number}}), (value_t{scalar_t{"42", kind::number}}));
}

TEST(Basic, ObjectComparisonTest) {
    using namespace string_literals;
    EXPECT_EQ((object_t{{"a", 1}}), (object_t{{"a", 1}}));
    EXPECT_EQ((object_t{{"a", "a"}}), (object_t{{"a", "a"}}));
    EXPECT_EQ((object_t{{"a", "a"s}}), (object_t{{"a", "a"s}}));
    EXPECT_EQ((object_t{{"a", "a"sv}}), (object_t{{"a", "a"sv}}));
}
