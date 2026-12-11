cmake_minimum_required(VERSION 3.20)
project(repomind CXX)
set(CMAKE_CXX_STANDARD 17)
add_executable(hello src/hello.cpp)

project(repomind C CXX)                       # 1 (edit your existing project line)
set(CMAKE_C_STANDARD 11)                      # 2

include(FetchContent)                         # 3
FetchContent_Declare(tscore                   # 4
  GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter.git
  GIT_TAG v0.25.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake)
FetchContent_Declare(tscpp
  GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter-cpp.git
  GIT_TAG v0.23.4
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR no-cmake)
FetchContent_MakeAvailable(tscore tscpp)      # 5

add_library(ts_core STATIC ${tscore_SOURCE_DIR}/lib/src/lib.c)       # 6
target_include_directories(ts_core                                   # 7
  PUBLIC  ${tscore_SOURCE_DIR}/lib/include
  PRIVATE ${tscore_SOURCE_DIR}/lib/src)

add_library(ts_cpp STATIC                                            # 8
  ${tscpp_SOURCE_DIR}/src/parser.c
  ${tscpp_SOURCE_DIR}/src/scanner.c)
target_include_directories(ts_cpp PRIVATE ${tscpp_SOURCE_DIR}/src)
target_link_libraries(ts_cpp PUBLIC ts_core)                         # 9

add_executable(parse_demo src/parse_demo.cpp)                        # 10
target_link_libraries(parse_demo ts_cpp)                             # 11