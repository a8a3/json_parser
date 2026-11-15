cmake_minimum_required(VERSION 3.24)
project(json LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Emit compile_commands.json so clangd/IDEs resolve include paths.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_library(json INTERFACE)
target_include_directories(json INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)

enable_testing()
add_subdirectory(tests)
