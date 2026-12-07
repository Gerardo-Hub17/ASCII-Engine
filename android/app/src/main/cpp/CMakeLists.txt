cmake_minimum_required(VERSION 3.22.1)

project(asciiengine LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

get_filename_component(ASCII_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../../../.. ABSOLUTE)
include(${ASCII_ROOT}/cmake/EngineSources.cmake)

add_library(native_app_glue STATIC
    ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
target_include_directories(native_app_glue PUBLIC
    ${ANDROID_NDK}/sources/android/native_app_glue)

add_library(asciiengine SHARED
    ${ASCII_ROOT}/platform/android/main.cpp
    ${ASCII_ENGINE_SOURCES})

target_include_directories(asciiengine PRIVATE ${ASCII_ENGINE_INCLUDES})

set_target_properties(asciiengine PROPERTIES
    LINK_FLAGS "-u ANativeActivity_onCreate -Wl,-z,max-page-size=16384")

target_link_libraries(asciiengine
    native_app_glue android aaudio EGL GLESv2 log)
