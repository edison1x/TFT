cmake_minimum_required(VERSION 3.24)
project(TFTStats CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optimise by default, unless the user asks for a Debug build.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# ---- Dependencies -----------------------------------------------------------
find_package(CURL REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)
find_path(RAPIDJSON_INCLUDE rapidjson/document.h REQUIRED)

# cpp-httplib is one header, so it is downloaded rather than installed.
# The version and hash are pinned so that every build uses identical code.
include(FetchContent)
FetchContent_Declare(httplib
  URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.18.3.tar.gz
  URL_HASH SHA256=a0567bcd6c3fe5cef1b329b96245119047f876b49e06cc129a36a7a8dffe173e
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  SOURCE_SUBDIR not-used)  # we only want the header, not its CMake project
FetchContent_MakeAvailable(httplib)

# ---- Core library: shared by the program and the tests ----------------------
add_library(tft_core STATIC
  src/comps.cpp src/config.cpp src/database.cpp src/demo.cpp src/http_client.cpp
  src/json_output.cpp src/ladder.cpp src/match_parser.cpp src/rate_limiter.cpp
  src/riot_api.cpp src/server.cpp src/set_info.cpp src/stats.cpp src/sync.cpp)
target_include_directories(tft_core PUBLIC src)
target_include_directories(tft_core SYSTEM PUBLIC
  ${RAPIDJSON_INCLUDE} ${httplib_SOURCE_DIR})
target_link_libraries(tft_core PUBLIC CURL::libcurl SQLite::SQLite3 Threads::Threads)
if(WIN32)
  target_link_libraries(tft_core PUBLIC ws2_32 crypt32)
endif()
if(NOT MSVC)
  target_compile_options(tft_core PUBLIC -Wall -Wextra)
endif()

add_executable(tft src/main.cpp)
target_link_libraries(tft PRIVATE tft_core)
# Lets the program find the dashboard files whichever folder it is run from.
target_compile_definitions(tft PRIVATE TFT_WEB_DIR="${CMAKE_SOURCE_DIR}/web")

# ---- Tests: run with `ctest --test-dir build` -------------------------------
enable_testing()
add_executable(tft_tests tests/tests.cpp)
target_link_libraries(tft_tests PRIVATE tft_core)
add_test(NAME tft_tests COMMAND tft_tests)
