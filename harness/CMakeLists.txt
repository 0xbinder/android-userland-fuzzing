cmake_minimum_required(VERSION 3.18)

if(NOT ANDROID_PLATFORM)
    set(ANDROID_PLATFORM 33 CACHE STRING "Android API level (33 = Android 13)")
endif()

if(NOT ANDROID_ABI)
    set(ANDROID_ABI "arm64-v8a" CACHE STRING "Android ABI")
endif()

project(Harness LANGUAGES C)

# Default to Debug (-g -O0) to match your clang command; pass -DCMAKE_BUILD_TYPE=Release for -O2
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type")
endif()

# Prebuilt shared libraries in harness/lib/
add_library(binderlabs SHARED IMPORTED)
set_target_properties(binderlabs PROPERTIES
    IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/lib/libbinderlabs.so"
)

add_library(jenv SHARED IMPORTED)
set_target_properties(jenv PROPERTIES
    IMPORTED_LOCATION "${CMAKE_CURRENT_SOURCE_DIR}/lib/libjenv.so"
)

# Harness executable
add_executable(harness "${CMAKE_CURRENT_SOURCE_DIR}/harness.c")

target_include_directories(harness PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")

target_link_libraries(harness PRIVATE binderlabs jenv log dl)

set_target_properties(harness PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    BUILD_WITH_INSTALL_RPATH ON
    INSTALL_RPATH "$ORIGIN"
)