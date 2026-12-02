#pragma once

#include <algorithm>
#include <cassert>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <concepts>
#include <expected>
#include <ostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <variant>
#include <vector>
#include <utility>

namespace json {

struct member_t;
struct value_t;

using key_t = std::string;
using object_t = std::vector<member_t>;
using array_t = std::vector<value_t>;

struct scalar_t {
    std::string text_val;

    // need to know the kind of the value for serialization
    enum class kind : std::uint8_t {null = 0, boolean, number, string};
    kind k{kind::null};

    bool operator==(const scalar_t&) const = default;
};

template<typename T>
concept is_char_type =
    std::same_as<std::remove_cv_t<T>, char>    ||
    std::same_as<std::remove_cv_t<T>, wchar_t> ||
    std::same_as<std::remove_cv_t<T>, char8_t> ||
    std::same_as<std::remove_cv_t<T>, char16_t>||
    std::same_as<std::remove_cv_t<T>, char32_t>;

template<typename T>
concept json_integral = 
    std::integral<T> &&
   !std::same_as<std::remove_cv_t<T>, bool> &&
   !is_char_type<T>;

template<typename T>
concept json_floating_point = 
    std::floating_point<T> && 
   !std::same_as<std::remove_cv_t<T>, long double>;

template<typename T>
concept json_string = std::constructible_from<std::string, T>;

enum class access_error : uint8_t {
    type_mismatch = 0,
    out_of_range,
    not_an_integer
};

struct value_t {
    using payload_t = std::variant<scalar_t, object_t, array_t>;
    payload_t payload;

    value_t() = default;
    value_t(scalar_t s);
    value_t(payload_t p);
    value_t(object_t o);
    value_t(array_t a);
    value_t(json_integral auto v);
    value_t(bool v);
    value_t(json_floating_point auto v);
    value_t(json_string auto v);
    value_t(std::nullptr_t);

    value_t(long double) = delete;  // std::to_chars has no long double overload
    value_t(char) = delete;         // ambiguous: the string "c", or the number 99?

    bool operator==(const value_t&) const = default;

    // access methods

    // reading...
    template<typename T>
    [[nodiscard]] std::expected<T, access_error> get() const;

    // first member with this key; nullptr if absent or not an object
    [[nodiscard]] const value_t* find(std::string_view key) const;
    // value with this key, or shared null value if absent or not an object
    [[nodiscard]] const value_t& operator[] (std::string_view key) const;
    // value with this idx, or shared null value if out of range, or not an array
    [[nodiscard]] const value_t& operator[] (std::size_t idx) const;

    // writing...
    [[nodiscard]] value_t* find(std::string_view key);
    // inserts a null member if missing;
    // null becomes an empty object;
    // the reference is invalidated by any later insert into the same object
    [[nodiscard]] value_t& operator[] (std::string_view key);
    // this must be an array, idx must be in range
    [[nodiscard]] value_t& operator[] (std::size_t idx);

private:
    [[nodiscard]] static std::string toString(auto v) {
        char buf[64];
        auto [ptr, err] = std::to_chars(buf, buf + sizeof(buf), v);
        assert(std::errc{} == err);
        return std::string(buf, ptr);
    }
    static const value_t& null_value();
};

struct member_t {
    key_t key;
    value_t value;

    bool operator==(const member_t&) const = default;
};

// constructors instantiate std::variant, which needs member_t complete
// GCC defers that instantiation, clang does not, these must stay below member_t
inline value_t::value_t(scalar_t s) : payload{std::move(s)} {}
inline value_t::value_t(payload_t p) : payload{std::move(p)} {}
inline value_t::value_t(object_t o) : payload{std::move(o)} {}
inline value_t::value_t(array_t a) : payload{std::move(a)} {}
value_t::value_t(json_integral auto v) : payload{scalar_t{toString(v), scalar_t::kind::number}} {}

inline value_t::value_t(bool v) 
    : payload(scalar_t{v ? "true" : "false", scalar_t::kind::boolean}) {}

value_t::value_t(json_floating_point auto v)
    : payload{std::isfinite(v) ? scalar_t{toString(v), scalar_t::kind::number}
                               : scalar_t{}} {}
 
value_t::value_t(json_string auto v)
    : payload{scalar_t{std::string{std::move(v)}, scalar_t::kind::string}} {}

inline value_t::value_t(std::nullptr_t) : payload(scalar_t{}) {}

static_assert(std::is_nothrow_move_constructible_v<value_t>);
static_assert(std::is_nothrow_move_constructible_v<member_t>);
static_assert(std::is_aggregate_v<member_t>);

inline const value_t* value_t::find(std::string_view key) const {
    if (const auto* o = std::get_if<object_t>(&payload)) {
        auto iter = std::ranges::find(*o, key, &member_t::key);
        return iter != std::end(*o) ? &iter->value : nullptr;
    }
    return nullptr;
}

inline value_t* value_t::find(std::string_view key) {
    return const_cast<value_t*>(std::as_const(*this).find(key));
}

inline const value_t& value_t::null_value() {
    static const value_t null_value{};
    return null_value;
}

inline const value_t& value_t::operator[](std::string_view key) const {
    const auto res = find(key);
    return res ? *res : null_value();
}

inline const value_t& value_t::operator[](std::size_t idx) const {
    if (const auto arr = std::get_if<array_t>(&payload)) {
        if (arr->size() > idx) return (*arr)[idx];
    }
    return null_value();
}

inline value_t& value_t::operator[] (std::string_view key) {
    auto s = std::get_if<scalar_t>(&payload);
    if (s && scalar_t::kind::null == s->k) {
        // null becomes empty object
        payload = object_t{};
    }
    auto o = std::get_if<object_t>(&payload);
    if (!o) {
        assert(false && "operator[](std::string_view): value is not an object");
        // NB!
        std::abort();
    }
    auto val = find(key);
    if (val) return *val;
    return o->emplace_back(std::string{key}, value_t{}).value;
}

inline value_t& value_t::operator[] (std::size_t idx) {
    auto a = std::get_if<array_t>(&payload);
    if (a) {
        if (idx < a->size()) return (*a)[idx];
        assert(false && "operator[](std::size_t): idx is out of range");
    } else {
        assert(false && "operator[](std::size_t): value is not an array");
    }
    // NB!
    std::abort();
}

template<typename T>
std::expected<T, access_error> value_t::get() const {
    const auto* s = std::get_if<scalar_t>(&payload);
    if (!s) {
        return std::unexpected(access_error::type_mismatch);
    }

    if constexpr (std::same_as<bool, T>) {
        if (scalar_t::kind::boolean != s->k)
            return std::unexpected(access_error::type_mismatch);
        return "true" == s->text_val;
    }
    else if constexpr (json_integral<T> || json_floating_point<T>) {
        if (scalar_t::kind::number != s->k)
            return std::unexpected(access_error::type_mismatch);

        const auto& text = s->text_val;
        T res{};
        const auto first = text.data();
        const auto last = first + text.size();
        const auto [ptr, ec] = std::from_chars( first, last, res);
        if (std::errc::result_out_of_range == ec || std::errc::invalid_argument == ec) {
            return std::unexpected(access_error::out_of_range);
        }
        if (ptr != last) {
            return std::unexpected(access_error::not_an_integer);
        }
        return res;
    } else if constexpr (std::same_as<std::string, T>) {
        if (scalar_t::kind::string != s->k)
            return std::unexpected(access_error::type_mismatch);
        return s->text_val;
    } else {
        static_assert(false, "get<T>: unsupported type");
    }
}

enum class parse_error : uint8_t {
    unknown = 0,
    empty_input,
    unsupported_literal,
    extra_text_after_value,
    invalid_number,
    unterminated_string,
    unsupported_escape,
    unsupported_symbol,
    unterminated_array,
    malformed_array,
    unexpected_end,
    unexpected_character,
    unterminated_object,
    missing_colon,
    malformed_key,
    too_deep
};

inline constexpr std::string_view to_string(parse_error err) noexcept {
    using namespace std::string_view_literals;
    switch (err) {
        case parse_error::unknown                : return "unknown"sv;
        case parse_error::empty_input            : return "empty_input"sv;
        case parse_error::unsupported_literal    : return "unsupported_literal"sv;
        case parse_error::extra_text_after_value : return "extra_text_after_value"sv;
        case parse_error::invalid_number         : return "invalid_number"sv;
        case parse_error::unterminated_string    : return "unterminated_string"sv;
        case parse_error::unsupported_escape     : return "unsupported_escape"sv;
        case parse_error::unsupported_symbol     : return "unsupported_symbol"sv;
        case parse_error::unterminated_array     : return "unterminated_array"sv;
        case parse_error::malformed_array        : return "malformed_array"sv;
        case parse_error::unexpected_end         : return "unexpected_end"sv;
        case parse_error::unexpected_character   : return "unexpected_character"sv;
        case parse_error::unterminated_object    : return "unterminated_object"sv;
        case parse_error::missing_colon          : return "missing_colon"sv;
        case parse_error::malformed_key          : return "malformed_key"sv;
        case parse_error::too_deep               : return "too_deep"sv;
    }
    return "invalid parse_error enum value"sv;
}

inline constexpr std::string_view to_string(access_error err) noexcept {
    using namespace std::string_view_literals;
    switch (err) {
        case access_error::type_mismatch  : return "type_mismatch"sv;
        case access_error::out_of_range   : return "out_of_range"sv;
        case access_error::not_an_integer : return "not_an_integer"sv;
    }
    return "invalid access_error enum value"sv;
}

inline std::ostream& operator<<(std::ostream& os, parse_error err) {
    os << to_string(err);
    return os;
}

inline std::ostream& operator<<(std::ostream& os, access_error err) {
    os << to_string(err);
    return os;
}

using parse_result = std::expected<value_t, parse_error>;

namespace details {

template<class... Ts> struct overloaded : Ts... {
    using Ts::operator()...;
};

inline void serialize_impl(const value_t& val, std::string& out) {
    std::visit(overloaded{
        [&] (const scalar_t& s) {
            switch (s.k) {
                case scalar_t::kind::string: {
                    out.append(1, '"').append(s.text_val).append(1, '"');
                    break;
                }
                case scalar_t::kind::null: {
                    out.append("null");
                    break;
                }
                case scalar_t::kind::number :
                    [[fallthrough]];
                case scalar_t::kind::boolean: {
                    out.append(s.text_val);
                    break;
                }
            }
        },

        [&] (const object_t& o) {
            out.append(1, '{');
            bool first = true;
            for (const auto& member: o ) {
                if (!first) {
                    out.append(1, ',');
                }
                first = false;
                out.append(1, '"')
                   .append(member.key)
                   .append(1, '"')
                   .append(1, ':');
                serialize_impl(member.value, out);
            }
            out.append(1, '}');
        },

        [&] (const array_t& a) {
            out.append(1, '[');
            bool first = true;
            for (const auto& entry: a) {
                if (!first) {
                    out.append(1, ',');
                }
                first = false;
                serialize_impl(entry, out);
            }
            out.append(1, ']');
        },
    }, val.payload);
}

struct parser_t {
    explicit parser_t(std::string_view json_str)
    : json_str_{json_str} {}

    parse_result parse() {
        skip(is_whitespace);
        if (at_end()) return std::unexpected(parse_error::empty_input);

        auto res = parse_value();
        if (!res) return res;

        skip(is_whitespace);
        if (at_end()) return res;

        return std::unexpected(parse_error::extra_text_after_value);
    }

private:

    parse_result parse_value() {
        depth_guard dg{depth_};
        if (depth_ > max_depth_) return std::unexpected(parse_error::too_deep);

        skip(is_whitespace);
        if (at_end()) return std::unexpected(parse_error::unexpected_end);

        char symb = current();
        switch (symb) {
            case 't' : 
                [[fallthrough]];
            case 'f' : 
                [[fallthrough]];
            case 'n' : {
                return parse_literal();
            }
            case '-':
                [[fallthrough]];
            case '0':
                [[fallthrough]];
            case '1':
                [[fallthrough]];
            case '2':
                [[fallthrough]];
            case '3':
                [[fallthrough]];
            case '4':
                [[fallthrough]];
            case '5':
                [[fallthrough]];
            case '6':
                [[fallthrough]];
            case '7':
                [[fallthrough]];
            case '8':
                [[fallthrough]];
            case '9':
                return parse_number();
            case '"' : 
                return parse_string();
            case '[' :
                return parse_array();
            case '{' :
                return parse_object();
        }
        return std::unexpected(parse_error::unexpected_character);
    }

    parse_result parse_literal() {
        using namespace std::string_view_literals;

        constexpr auto true_val = "true"sv;
        constexpr auto false_val = "false"sv;
        constexpr auto null_val = "null"sv;

        value_t res;
        if (json_str_.substr(position_).starts_with(true_val)) {
            position_ += true_val.length();
            res = value_t{true};
        } else if (json_str_.substr(position_).starts_with(false_val)) {
            position_ += false_val.length();
            res = value_t{false};
        } else if (json_str_.substr(position_).starts_with(null_val)) {
            position_ += null_val.length();
            res = value_t{nullptr};
        } else {
            return std::unexpected(parse_error::unsupported_literal);
        }

        if (at_end()) return res;
        if(!is_ascii_alnum(current())) return res;
        return std::unexpected(parse_error::unsupported_literal);
    }

    parse_result parse_string() {
        return read_string().transform([] (std::string s) {
            return value_t{std::move(s)};
        });
    }

    std::expected<std::string, parse_error> read_string() {
        advance(); // skip opening quote
        auto is_plain_str = [] (char c) { 
            return '"' != c && '\\' != c && static_cast<unsigned char>(c) >= 0x20; 
        };

        const auto str_begin = position_;
        const auto str_len = skip(is_plain_str);
        if (at_end()) return std::unexpected(parse_error::unterminated_string);
        if (at('\\')) return std::unexpected(parse_error::unsupported_escape);
        if (at('"')) {
            advance(); // skip closing quote
            return std::string{json_str_.substr(str_begin, str_len)};
        }
        return std::unexpected(parse_error::unsupported_symbol);
    }

    parse_result parse_array() {
        advance();  // skip opening bracket
        skip(is_whitespace);

        array_t arr;
        if (at(']')) {
            advance();
            return arr;
        }

        while (true) {
            auto res = parse_value();
            if (!res) return res;
            arr.emplace_back(std::move(*res));
            skip(is_whitespace);
            if (at(',')) {
                advance();
            } else if (at(']')) {
                advance();
                break; // while
            } else if (at_end()) {
                return std::unexpected(parse_error::unterminated_array);
            } else {
                return std::unexpected(parse_error::malformed_array);
            }
        }
        return arr; 
    }

    parse_result parse_object() {

        advance();  // skip '{'
        skip(is_whitespace);
        object_t res;
        if (at('}')) {
            advance(); // skip '}'
            return res;
        }
        while (true) {
            skip(is_whitespace);
            if (at_end()) return std::unexpected(parse_error::unexpected_end);

            // 1) key
            if (!at('"')) return std::unexpected(parse_error::malformed_key);
            auto key = read_string();
            if (!key) return std::unexpected(key.error());

            // 2) colon
            skip(is_whitespace);
            if (at_end()) return std::unexpected(parse_error::unexpected_end);

            if (!at(':')) return std::unexpected(parse_error::missing_colon);
            advance();

            // 3) value
            auto value = parse_value();
            if (!value) return std::unexpected(value.error());
            res.emplace_back(member_t{std::move(*key), std::move(*value)});

            skip(is_whitespace);
            if (at(',')) {
                advance();
            } else if (at('}')) {
                advance();  // skip '}'
                return res;
            } else if (at_end()) {
                return std::unexpected(parse_error::unterminated_object);
            } else {
                return std::unexpected(parse_error::unexpected_character);
            }
        }
    }

    parse_result parse_number() {
        const auto start = position_;

        // 1) sign
        if (at('-')) advance();

        // 2) integer part
        if (at('0')) advance();
        else if (!at_end() && is_digit(current())) {
            skip(is_digit);
        } else {
            return std::unexpected(parse_error::invalid_number);
        }

        // 3) fraction (optional)
        if (at('.')) {
            advance();
            if (0 == skip(is_digit))
                return std::unexpected(parse_error::invalid_number);
        }
        
        // 4) exponent (optional)
        if (at('e') || at('E')) {
            advance();
            if (at('-') || at('+')) advance();
            if (0 == skip(is_digit))
                return std::unexpected(parse_error::invalid_number);
        }

        auto num_text_representation = json_str_.substr(start, position_ - start);
        return scalar_t{
            .text_val = std::string{num_text_representation},
            .k = scalar_t::kind::number
        };
    }

    static constexpr bool is_ascii_alnum(char c) noexcept {
        return (c >= '0' && c <= '9') || 
               (c >= 'a' && c <= 'z') ||
               (c >= 'A' && c <= 'Z');
    }

    static constexpr bool is_digit(char c) noexcept {
        return c >= '0' && c <= '9';
    }

    static constexpr bool is_whitespace(char c) noexcept {
        return ' ' == c || '\r' == c || '\n' == c || '\t' == c;
    }

    std::size_t skip(std::predicate<char> auto predicate) noexcept {
        const auto start = position_;
        while (!at_end() && predicate(current())) advance();
        return position_ - start;
    }

    [[nodiscard]] constexpr char current() const noexcept { return json_str_[position_]; }
    [[nodiscard]] constexpr bool at_end() const noexcept { return position_ >= json_str_.length(); }
    [[nodiscard]] constexpr bool at(char c) const noexcept { 
        return !at_end() && c == current();
    }
    constexpr void advance() noexcept { ++position_; }

    std::string_view json_str_{};
    std::size_t position_{};  // current parser position

    static constexpr std::size_t max_depth_{512};
    std::size_t depth_{};     // current depth of recursive call

    class depth_guard {
    public:
        explicit depth_guard(std::size_t& depth) noexcept : depth_{depth} {++depth_;}
        ~depth_guard() {
            assert(depth_ > 0);
            --depth_;
        }

        depth_guard(const depth_guard&) = delete;
        depth_guard& operator=(const depth_guard&) = delete;

        depth_guard(depth_guard&&) = delete;
        depth_guard& operator=(depth_guard&&) = delete;

    private:
        std::size_t& depth_; 
    };
};

} // namespace details

inline std::string serialize(const value_t& root) {
    std::string res;
    details::serialize_impl(root, res);
    return res;
}

inline parse_result deserialize(std::string_view json_str) {
    details::parser_t parser{json_str};
    return parser.parse();
}

} // namespace json
