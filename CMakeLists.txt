cmake_minimum_required(VERSION 3.20)
project(knumatic_daemon VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── nlohmann/json ─────────────────────────────────────────────────────────
include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.11.3
    GIT_SHALLOW    TRUE
)
set(JSON_BuildTests OFF CACHE BOOL "" FORCE)
set(JSON_Install   OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(nlohmann_json)

# ── Sources ───────────────────────────────────────────────────────────────
file(GLOB_RECURSE DAEMON_SOURCES "src/*.cpp")
list(FILTER DAEMON_SOURCES EXCLUDE REGEX ".*_cli\\.cpp$")
list(FILTER DAEMON_SOURCES EXCLUDE REGEX ".*_probe\\.cpp$")

add_executable(knumatic-daemon ${DAEMON_SOURCES})

target_include_directories(knumatic-daemon PRIVATE src)

# ── Compile options ───────────────────────────────────────────────────────
if(MSVC)
    target_compile_options(knumatic-daemon PRIVATE /W4 /WX- /MP /utf-8)
    target_compile_definitions(knumatic-daemon PRIVATE _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN)
else()
    target_compile_options(knumatic-daemon PRIVATE -Wall -Wextra -O2)
endif()

# ── OpenCL (optional — GPU attention kernels) ─────────────────────────────
find_package(OpenCL QUIET)
if(OpenCL_FOUND)
    target_link_libraries(knumatic-daemon PRIVATE OpenCL::OpenCL)
    target_compile_definitions(knumatic-daemon PRIVATE KNUMATIC_OPENCL=1)
    message(STATUS "OpenCL found — GPU attention kernels enabled")
else()
    message(STATUS "OpenCL not found — GPU attention kernels disabled")
endif()

# ── Threads ───────────────────────────────────────────────────────────────
find_package(Threads REQUIRED)
target_link_libraries(knumatic-daemon PRIVATE Threads::Threads nlohmann_json::nlohmann_json)

# ── Install ───────────────────────────────────────────────────────────────
install(TARGETS knumatic-daemon DESTINATION bin)
