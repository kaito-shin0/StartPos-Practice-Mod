cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(startpos-practice VERSION 1.13.0)

# Pulls in the Geode SDK from the GEODE_SDK environment variable.
add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)

file(GLOB_RECURSE SP_SOURCES CONFIGURE_DEPENDS
    src/*.cpp
    src/**/*.cpp
)

add_library(${PROJECT_NAME} SHARED ${SP_SOURCES})

setup_geode_mod(${PROJECT_NAME})
