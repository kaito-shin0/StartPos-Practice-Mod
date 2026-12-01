cmake_minimum_required(VERSION 3.21)
project(startpos-tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Use the same matjson source that the Geode 6.0.0 build resolved.
if(NOT MATJSON_SOURCE)
    message(FATAL_ERROR "Pass -DMATJSON_SOURCE=/path/to/Geode/cpm-cache/json/<hash>")
endif()
add_subdirectory(${MATJSON_SOURCE} matjson)
add_executable(payload-tests payload_tests.cpp ../src/WebhookPayload.cpp)
target_include_directories(payload-tests PRIVATE ../src)
target_link_libraries(payload-tests PRIVATE matjson)