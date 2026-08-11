cmake_minimum_required(VERSION 3.15)
project(UltimateEngine VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG -march=native -flto -Wall -Wextra")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0 -Wall -Wextra")

add_executable(ultimate_engine
    src/main.cpp
    src/matching_core.cpp
    src/trigger_engine.cpp
    src/iceberg_manager.cpp
    src/risk_controls.cpp
    src/order_book.cpp
    src/execution_router.cpp
)

target_include_directories(ultimate_engine PRIVATE src)
