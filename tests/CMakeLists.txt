include(FetchContent)

FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
)

FetchContent_MakeAvailable(googletest)

add_library(json_warnings INTERFACE)
target_compile_options(json_warnings 
INTERFACE
    -Wall
    -Wextra
    -Wshadow
    -Wpedantic
    -Wconversion
)

add_executable(json_test 
    access_test.cpp
    common_test.cpp
    deserialization_test.cpp
    get_test.cpp
    helpers_test.cpp
    serialization_test.cpp
    subscript_test.cpp
)

target_link_libraries(json_test 
PRIVATE
    json
    json_warnings
    GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(json_test)
