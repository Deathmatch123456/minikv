cmake_minimum_required(VERSION 3.16)
project(minikv VERSION 0.1.0 LANGUAGES CXX)
find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(minikv_core
    src/parser.cpp
    src/network.cpp
    src/config.cpp
    src/logger.cpp
    src/persistence.cpp
    src/processor.cpp
    src/storage.cpp
)
target_include_directories(minikv_core PUBLIC include)
target_link_libraries(minikv_core PUBLIC Threads::Threads)

if(WIN32)
    target_compile_definitions(minikv_core PUBLIC NOMINMAX)
    target_link_libraries(minikv_core PUBLIC ws2_32)
endif()

add_executable(minikv src/main.cpp)
target_link_libraries(minikv PRIVATE minikv_core)

add_executable(minikv-server src/server_main.cpp)
target_link_libraries(minikv-server PRIVATE minikv_core)

add_executable(minikv-client src/client_main.cpp)
target_link_libraries(minikv-client PRIVATE minikv_core)

add_executable(minikv-bench benchmarks/bench.cpp)
target_link_libraries(minikv-bench PRIVATE minikv_core)

include(CTest)
if(BUILD_TESTING)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    add_executable(minikv_tests
        tests/test_parser.cpp
        tests/test_persistence.cpp
        tests/test_network.cpp
        tests/test_config.cpp
        tests/test_storage.cpp
    )
    target_link_libraries(minikv_tests PRIVATE minikv_core GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(minikv_tests)
endif()
