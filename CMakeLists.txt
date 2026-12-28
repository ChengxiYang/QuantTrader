cmake_minimum_required(VERSION 3.16)

project(QuantTrader LANGUAGES C CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
   NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR "QuantTrader requires Linux with GCC/G++")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type (Debug, Release, RelWithDebInfo)" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(QT_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)
option(QT_NATIVE_ARCH "Enable -march=native in Release/RelWithDebInfo builds" ON)
option(QT_ENABLE_ASAN "Enable AddressSanitizer + UBSan" OFF)
option(QT_ENABLE_TSAN "Enable ThreadSanitizer" OFF)

# In-process hot-path latency telemetry: default OFF in Release (zero-overhead production), ON in Debug
set(QT_TELEMETRY_DEFAULT OFF)
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(QT_TELEMETRY_DEFAULT ON)
endif()
option(QT_ENABLE_TELEMETRY "Enable in-process hot-path latency telemetry and periodic reporting" ${QT_TELEMETRY_DEFAULT})
if(QT_ENABLE_TELEMETRY)
    add_compile_definitions(QT_ENABLE_TELEMETRY=1)
else()
    add_compile_definitions(QT_ENABLE_TELEMETRY=0)
endif()

# Global compiler flags
add_compile_options(-Wall -Wextra -Wpedantic -Wno-unused-parameter)
if(QT_WARNINGS_AS_ERRORS)
    add_compile_options(-Werror)
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    add_compile_options(-O3 -fno-omit-frame-pointer)
    if(QT_NATIVE_ARCH)
        add_compile_options(-march=native)
    endif()
endif()

if(QT_ENABLE_ASAN)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
elseif(QT_ENABLE_TSAN)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()

# External dependencies
find_package(Threads REQUIRED)
find_package(yaml-cpp REQUIRED)
if(TARGET yaml-cpp::yaml-cpp)
    set(QT_YAML_TARGET yaml-cpp::yaml-cpp)
else()
    set(QT_YAML_TARGET yaml-cpp)
endif()

find_package(fmt REQUIRED)

# Output layout
set(QT_OUT_BASE "${CMAKE_BINARY_DIR}/out/${CMAKE_BUILD_TYPE}")
set(QT_LIB_DIR  "${QT_OUT_BASE}/lib")
set(QT_BIN_DIR  "${QT_OUT_BASE}/bin")
set(QT_PLUG_DIR "${QT_BIN_DIR}/plugins")

# Third-party Gateway / MarketData SDKs (organized per vendor under deps/<vendor>/{include,lib})
set(XTP_SDK_DIR "${CMAKE_SOURCE_DIR}/deps/xtp" CACHE PATH "XTP SDK root directory (contains include/ and lib/)")
set(QT_XTP_DEFAULT OFF)
if(EXISTS "${XTP_SDK_DIR}/include/xtp_trader_api.h" AND EXISTS "${XTP_SDK_DIR}/lib/libxtptraderapi.so")
    set(QT_XTP_DEFAULT ON)
endif()
option(QT_BUILD_XTP "Build the XTP trade gateway plugin skeleton" ${QT_XTP_DEFAULT})

set(ROOTNET_SDK_DIR "${CMAKE_SOURCE_DIR}/deps/rootnet" CACHE PATH "RootNet (根网) trade gateway SDK root directory (contains include/ and lib/)")
set(QT_ROOTNET_DEFAULT OFF)
if(EXISTS "${ROOTNET_SDK_DIR}/include/UAPIClientApi.h" AND EXISTS "${ROOTNET_SDK_DIR}/lib/libRNUAPI.so")
    set(QT_ROOTNET_DEFAULT ON)
endif()
option(QT_BUILD_ROOTNET "Build the RootNet trade gateway plugin" ${QT_ROOTNET_DEFAULT})

# Core libraries & app (strictly acyclic DAG)
add_subdirectory(src/Common)
add_subdirectory(src/Core)
add_subdirectory(src/Gateway)
add_subdirectory(src/Engine)
add_subdirectory(src/Strategy)
add_subdirectory(src/App)

# Tests, mocks, backtest & benchmarks
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
