cmake_minimum_required(VERSION 3.18)

if(NOT ANDROID_PLATFORM)
    set(ANDROID_PLATFORM 33 CACHE STRING "Android API level (33 = Android 13)")
endif()

project(JavaEnvironmentInit LANGUAGES C)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type")
endif()

find_library(log-lib log REQUIRED)

# Native Library
# ==============

add_library(jenv SHARED "${CMAKE_CURRENT_SOURCE_DIR}/jenv.c")

target_include_directories(jenv PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(jenv PRIVATE ${log-lib} dl)
set_target_properties(jenv PROPERTIES POSITION_INDEPENDENT_CODE ON)