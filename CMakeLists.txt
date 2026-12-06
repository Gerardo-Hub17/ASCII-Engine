cmake_minimum_required(VERSION 3.16)

project(ASCIIEngine
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Motor + juego, sin nada especifico de plataforma.
set(ASCII_ROOT ${CMAKE_CURRENT_SOURCE_DIR})
include(cmake/EngineSources.cmake)

add_library(ascii_engine STATIC ${ASCII_ENGINE_SOURCES})
target_include_directories(ascii_engine PUBLIC ${ASCII_ENGINE_INCLUDES})

add_executable(ascii_terminal platform/terminal/main.cpp)
target_link_libraries(ascii_terminal PRIVATE ascii_engine)

add_executable(ascii_prototype examples/prototype_001/main.cpp)
target_link_libraries(ascii_prototype PRIVATE ascii_engine)

enable_testing()
add_executable(ascii_tests tests/test_main.cpp)
target_link_libraries(ascii_tests PRIVATE ascii_engine)
add_test(NAME engine COMMAND ascii_tests ${CMAKE_CURRENT_SOURCE_DIR}/assets)

if(NOT MSVC)
    target_compile_options(ascii_engine PRIVATE -Wall -Wextra)
endif()
