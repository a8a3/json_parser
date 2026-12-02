# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project state

A from-scratch, header-only C++23 JSON parser for a Maelstrom-style messenger.

Done: the data model, `json::serialize`, `json::deserialize` for every JSON value type (with a nesting-depth limit), and access methods for reading and writing a `value_t`.
Not done yet:
- **String escapes in both directions.** `deserialize` rejects any `\` with `parse_error::unsupported_escape`; `serialize` writes strings unescaped, so a string containing `"` or `\` produces invalid JSON (`Serialization.Escaping` is a `GTEST_SKIP`).

## Build and test

```bash
cmake -S . -B build            # first time / after CMakeLists changes
cmake --build build            # build
ctest --test-dir build         # run all tests
ctest --test-dir build -V      # with test output

./build/tests/json_test --gtest_filter='Deserialization.*'   # run a subset directly
```

Test suites, all in one executable `json_test`:

| suite | file | covers |
|---|---|---|
| `Basic.*` | [tests/common_test.cpp](tests/common_test.cpp) | equality |
| `Serialization.*` | [tests/serialization_test.cpp](tests/serialization_test.cpp) | `serialize` |
| `Deserialization.*`, `RoundTripTest.*` | [tests/deserialization_test.cpp](tests/deserialization_test.cpp) | `deserialize` |
| `Access.Find*` | [tests/access_test.cpp](tests/access_test.cpp) | `find` |
| `Access.Get*` | [tests/get_test.cpp](tests/get_test.cpp) | `get<T>` |
| `Subscript.*`, `SubscriptWrite.*`, `SubscriptWriteDeathTest.*` | [tests/subscript_test.cpp](tests/subscript_test.cpp) | both `operator[]` overloads, `push_back` |
| `Helpers.*` | [tests/helpers_test.cpp](tests/helpers_test.cpp) | `is_*()`, `size()`, `as_array()`, `as_object()` |

A new test file must be added to `add_executable(json_test ...)` in [tests/CMakeLists.txt](tests/CMakeLists.txt). The death tests rely on `std::abort()`, so they pass with and without `NDEBUG`. The test target links an INTERFACE target `json_warnings` (`-Wall -Wextra -Wshadow -Wpedantic -Wconversion`); keep the build warning-free.

GoogleTest v1.15.2 is pulled in via `FetchContent` on first configure (needs network); it lands in `build/_deps/`. `build/` is generated and ignored by git (see [.gitignore](.gitignore)); do not edit anything under it.

## Architecture

Everything is in [include/json.hpp](include/json.hpp), namespace `json`.

- **`json` is an INTERFACE CMake target.** It is header-only and exports only `include/`. Adding a `.cpp` means turning it into a real library in the root [CMakeLists.txt](CMakeLists.txt).
- **Data model:** `value_t { std::variant<scalar_t, object_t, array_t> payload; }`.
  - `scalar_t` must stay the first alternative, so that a default-constructed `value_t` is JSON `null`.
  - `scalar_t` stores the **raw text** plus a `kind` (`null | boolean | number | string`). Numbers are checked against the JSON grammar while parsing, but are not converted to C++ numbers until they are read with `get<T>`.
  - `object_t` is `std::vector<member_t>` with `member_t { key_t key; value_t value; }`, not a map. Insertion order is kept and duplicate keys can be stored, so key lookups are linear scans by design.
- **`value_t` constructors** take C++ values: integers, floating point (NaN and infinity become `null`), strings, `bool` and `nullptr`. Taking `char` or `long double` is deliberately a compile error (`= delete`). The concepts `json_integral`, `json_floating_point` and `is_char_type` decide which types are accepted: `char`, `wchar_t`, `char8_t`, `char16_t` and `char32_t` are excluded, while `signed char` / `unsigned char` stay allowed because they are `std::int8_t` / `std::uint8_t`.
- **Member functions are declared in `value_t` but defined after `member_t`**: the constructors because clang needs `member_t` to be complete there, and the access methods because they read `member_t::key`. Keep new member function bodies there too.
- **Access methods.** Reading (all `const`):
  - `find(key)` returns a pointer to the first member with that key, or `nullptr`. It is the only way to tell a missing key from one whose value is `null`.
  - `operator[](key)` and `operator[](idx)` return the member / element, or a shared `static const` null value (`null_value()`) on any miss, so chains like `doc["a"]["b"][0]` never fail.
  - `get<T>()` converts a scalar and returns `std::expected<T, access_error>` (`type_mismatch`, `out_of_range`, `not_an_integer`). It supports `bool`, integers, floating point and `std::string`, never converts between JSON kinds, and uses `std::from_chars` on the stored text.
  - `is_null()`, `is_bool()`, `is_number()`, `is_string()`, `is_object()`, `is_array()`; `size()` (0 for a scalar); `as_array()` / `as_object()` return a `std::span`, empty for the wrong type.
- **Writing** (non-`const` overloads):
  - `operator[](key)` appends a null member if the key is missing and turns a null value into an empty object, so `doc["a"]["b"] = 1` builds both levels. `push_back(v)` turns null into an empty array.
  - `operator[](idx)` never grows the array.
  - Assigning works through the converting constructors: `doc["a"] = 1`. There is no `set()`.
  - **Wrong type or out-of-range index is a programmer error**: `assert` plus `std::abort()`, so release builds stop too. Never return the shared null value from a writing function.
  - **A non-`const` document inserts even when only reading** (`doc["x"].get<int>()` adds `"x": null`), the same as `std::map`. Read through a `const&`, `std::as_const`, or `find`.
  - Returned references point into a `std::vector` and are invalidated by any later insert into the same object or array, including `doc["a"] = doc["b"]` when `"a"` is new.
- **Parser:** `details::parser_t`, a recursive-descent parser over a `std::string_view` that builds the whole tree in memory.
  - `parse_value` dispatches on the first character to `parse_literal`, `parse_number`, `parse_string`, `parse_array` or `parse_object`.
  - Each `parse_value` call increments the depth through an RAII `depth_guard`. More than 512 nested values gives `parse_error::too_deep`.
  - Small helpers: `skip(predicate)` returns how many characters it skipped, `at(c)`, `at_end()`, `current()`, `advance()`.
  - A nested error is returned to the caller unchanged.
- **Errors use `std::expected`, never exceptions**: `std::expected<value_t, parse_error>` (`parse_result`) for parsing, `std::expected<T, access_error>` for `get<T>`. Both error types are `enum class`es with `to_string` and `operator<<`; `parse_error` does not record a position. Choose the error code by what went wrong: input that ends early is `unexpected_end`, `unterminated_array` or `unterminated_object`; a wrong character is `unexpected_character`, `malformed_array`, `malformed_key` or `missing_colon`.
- **`serialize`** walks the tree with `std::visit` and the `details::overloaded` helper. Output is compact, with no whitespace.

## Toolchain

C++23 with no compiler extensions (set in the root [CMakeLists.txt](CMakeLists.txt)); developed with GCC 13. Use C++23 features where the compiler supports them. GCC 13 does **not** have deducing `this` (so `const` / non-`const` pairs are written out, with the non-`const` `find` reusing the `const` one through `const_cast`), `std::ranges::to` or `std::print`. It **does** accept `static_assert(false)` in a discarded `if constexpr` branch. clang with libstdc++ has no `std::expected`; clang with libc++ does.
