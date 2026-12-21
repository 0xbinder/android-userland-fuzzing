# ===============================================
# Compile afl-fuzz & frida_mode for Android 13+
# Based on original by Eric Le Guevel (2023-03-28)
# ===============================================

cmake_minimum_required(VERSION 3.18) # file(ARCHIVE_EXTRACT) requires >= 3.18

if(NOT ANDROID_PLATFORM)
    set(ANDROID_PLATFORM 33 CACHE STRING "Android API level (33 = Android 13)")
endif()

project(AFLppAndroid LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type")
endif()

add_compile_options(
    -Wno-pointer-sign
    -Wno-pointer-arith
    -Wno-sign-compare
    -Wno-unused-parameter
    -Wno-unused-function
    -Wno-format
    -Wno-user-defined-warnings
    -Wno-macro-redefined
    -Wno-deprecated
    -Wno-deprecated-declarations
)

# ========
# afl-fuzz
# ========

file(GLOB afl-fuzz-c CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-fuzz*.c")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-main.c")
    list(APPEND afl-fuzz-c "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-main.c")
endif()

add_executable(
    afl-fuzz
    ${afl-fuzz-c}
    "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-common.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-forkserver.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-sharedmem.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-performance.c"
)

target_include_directories(afl-fuzz AFTER PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_compile_definitions(
    afl-fuzz
    PRIVATE DOC_PATH=\"/usr/local/share/doc/afl\"
    PRIVATE BIN_PATH=\"/usr/local/bin\"
    PRIVATE AFL_PATH=\"/usr/local/lib/afl\"
    PRIVATE _FORTIFY_SOURCE=2
)

target_compile_options(afl-fuzz PRIVATE -O2)
target_link_libraries(afl-fuzz PRIVATE dl m)
set_target_properties(afl-fuzz PROPERTIES POSITION_INDEPENDENT_CODE ON)

# ==========
# frida_mode
# ==========

# Support -DFRIDA_VERSION=... or FRIDA_VERSION=... environment variable.
# Default matches AFL++ 5.02c (GUM_DEVKIT_VERSION=17.9.3).
# Use -DFRIDA_VERSION=17.24.3 for AFL++ 5.04a+, or -DFRIDA_VERSION=16.0.13 for AFL++ 4.06c.
if(NOT FRIDA_VERSION)
    if(DEFINED ENV{FRIDA_VERSION} AND NOT "$ENV{FRIDA_VERSION}" STREQUAL "")
        set(FRIDA_VERSION "$ENV{FRIDA_VERSION}" CACHE STRING "Frida version")
    else()
        set(FRIDA_VERSION "17.9.3" CACHE STRING "Frida version")
    endif()
endif()
message(STATUS "Frida version: ${FRIDA_VERSION}")

# Map ANDROID_ABI to Frida devkit architecture name
if(ANDROID_ABI STREQUAL "arm64-v8a")
    set(FRIDA_ARCH "arm64")
elseif(ANDROID_ABI STREQUAL "armeabi-v7a")
    set(FRIDA_ARCH "arm")
elseif(ANDROID_ABI STREQUAL "x86_64")
    set(FRIDA_ARCH "x86_64")
elseif(ANDROID_ABI STREQUAL "x86")
    set(FRIDA_ARCH "x86")
else()
    message(FATAL_ERROR "Unsupported ANDROID_ABI for frida_mode: ${ANDROID_ABI}")
endif()

set(FRIDA_REPO_URL "https://github.com/frida/frida/releases/download")
set(FRIDA_GDK_TARBALL "frida-gumjs-devkit-${FRIDA_VERSION}-android-${FRIDA_ARCH}.tar.xz")
set(FRIDA_GDK_TARBALL_PATH "${CMAKE_CURRENT_BINARY_DIR}/${FRIDA_GDK_TARBALL}")
set(FRIDA_GDK_URL "${FRIDA_REPO_URL}/${FRIDA_VERSION}/${FRIDA_GDK_TARBALL}")
set(FRIDA_DIR "${CMAKE_CURRENT_BINARY_DIR}/frida-${FRIDA_VERSION}-${FRIDA_ARCH}")

if(NOT EXISTS "${FRIDA_DIR}/libfrida-gumjs.a")
    if(NOT EXISTS "${FRIDA_GDK_TARBALL_PATH}")
        message(STATUS "Downloading ${FRIDA_GDK_URL} ...")
        file(DOWNLOAD "${FRIDA_GDK_URL}" "${FRIDA_GDK_TARBALL_PATH}"
             SHOW_PROGRESS
             STATUS DOWNLOAD_STATUS)
        list(GET DOWNLOAD_STATUS 0 DOWNLOAD_CODE)
        list(GET DOWNLOAD_STATUS 1 DOWNLOAD_MSG)
        if(NOT DOWNLOAD_CODE EQUAL 0)
            file(REMOVE "${FRIDA_GDK_TARBALL_PATH}")
            message(FATAL_ERROR "Failed to download Frida devkit (${DOWNLOAD_CODE}): ${DOWNLOAD_MSG}")
        endif()
    endif()

    file(ARCHIVE_EXTRACT INPUT "${FRIDA_GDK_TARBALL_PATH}" DESTINATION "${FRIDA_DIR}")

    if(NOT EXISTS "${FRIDA_DIR}/libfrida-gumjs.a")
        message(FATAL_ERROR "Extraction failed: ${FRIDA_DIR}/libfrida-gumjs.a not found")
    endif()
endif()

# Generates api.c from api.js using pure CMake (no bash/xxd/sed/GNU stat required)
set(API_JS "${CMAKE_CURRENT_SOURCE_DIR}/frida_mode/src/js/api.js")
set(API_C "${CMAKE_CURRENT_BINARY_DIR}/api.c")

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${API_JS}")

file(READ "${API_JS}" API_JS_HEX HEX)
file(SIZE "${API_JS}" API_JS_LEN)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1, " API_JS_BYTES "${API_JS_HEX}")
file(WRITE "${API_C}"
    "unsigned char api_js[] = {\n"
    "  ${API_JS_BYTES}\n"
    "};\n"
    "unsigned int api_js_len = ${API_JS_LEN};\n"
)

# Generates afl-frida-trace.so library
file(GLOB_RECURSE FRIDA_MODE_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/frida_mode/src/*.c")
# Avoid duplicate api_js symbols if api.c was previously generated in-tree by make
list(FILTER FRIDA_MODE_SRCS EXCLUDE REGEX ".*/api\\.c$")

set(FRIDA_MAP "${CMAKE_CURRENT_SOURCE_DIR}/frida_mode/frida.map")

add_library(
    afl-frida-trace
    SHARED
    ${FRIDA_MODE_SRCS}
    "${API_C}"
    "${CMAKE_CURRENT_SOURCE_DIR}/instrumentation/afl-compiler-rt.o.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/afl-performance.c"
)

target_include_directories(
    afl-frida-trace
    AFTER
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/frida_mode/include"
    PRIVATE "${FRIDA_DIR}"
)

target_link_directories(afl-frida-trace PRIVATE "${FRIDA_DIR}")

set_target_properties(afl-frida-trace PROPERTIES
    PREFIX ""
    LINKER_LANGUAGE CXX
    POSITION_INDEPENDENT_CODE ON
    LINK_DEPENDS "${FRIDA_MAP}"
)

target_link_options(
    afl-frida-trace
    PRIVATE
    -static-libstdc++
    -Wl,-z,noexecstack
    -Wl,--gc-sections
    -Wl,--exclude-libs,ALL
    "-Wl,--version-script=${FRIDA_MAP}"
)

target_link_libraries(
    afl-frida-trace
    PRIVATE frida-gumjs
    PRIVATE log
    PRIVATE dl
    PRIVATE m
)