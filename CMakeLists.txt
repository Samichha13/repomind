cmake_minimum_required(VERSION 3.20)
project(repomind C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD 11)

include(FetchContent)
FetchContent_Declare(tscore
  GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter.git
  GIT_TAG v0.25.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake)
FetchContent_Declare(tscpp
  GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter-cpp.git
  GIT_TAG v0.23.4
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(tscore tscpp)

add_library(ts_core STATIC ${tscore_SOURCE_DIR}/lib/src/lib.c)
target_include_directories(ts_core
  PUBLIC  ${tscore_SOURCE_DIR}/lib/include
  PRIVATE ${tscore_SOURCE_DIR}/lib/src)

add_library(ts_cpp STATIC
  ${tscpp_SOURCE_DIR}/src/parser.c
  ${tscpp_SOURCE_DIR}/src/scanner.c)
target_include_directories(ts_cpp PRIVATE ${tscpp_SOURCE_DIR}/src)
target_link_libraries(ts_cpp PUBLIC ts_core)

add_executable(repomind src/main.cpp)
target_link_libraries(repomind ts_cpp)