cmake_minimum_required(VERSION 3.20)
project(latency_forensics CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -fno-exceptions -fno-rtti -flto")

find_package(Threads REQUIRED)

find_package(OpenSSL QUIET)
if(NOT OpenSSL_FOUND)
    find_path(OPENSSL_INCLUDE_DIR openssl/evp.h
        PATHS /usr/include/node /usr/local/include/node
        NO_DEFAULT_PATH)
    if(OPENSSL_INCLUDE_DIR)
        message(STATUS "Using Node.js bundled OpenSSL headers: ${OPENSSL_INCLUDE_DIR}")
        find_library(OPENSSL_CRYPTO_LIBRARY
            NAMES crypto libcrypto
            PATHS /usr/lib /usr/lib/x86_64-linux-gnu /usr/local/lib)
        if(OPENSSL_CRYPTO_LIBRARY)
            set(OpenSSL_FOUND TRUE)
            set(OPENSSL_LIBRARIES ${OPENSSL_CRYPTO_LIBRARY})
        endif()
    endif()
endif()

if(NOT OpenSSL_FOUND)
    message(FATAL_ERROR "OpenSSL not found. Install libssl-dev or ensure Node.js headers are available.")
endif()

find_path(SQLITE3_INCLUDE_DIR sqlite3.h PATHS /usr/include /usr/local/include)
find_library(SQLITE3_LIB NAMES sqlite3 libsqlite3
    PATHS /usr/lib /usr/lib/x86_64-linux-gnu /usr/local/lib)

if(NOT SQLITE3_LIB)
    message(FATAL_ERROR "libsqlite3 not found.")
endif()

if(NOT SQLITE3_INCLUDE_DIR)
    message(STATUS "sqlite3.h not found via system; using bundled stub at storage/sqlite3_stub.h")
    set(SQLITE3_INCLUDE_DIR ${CMAKE_SOURCE_DIR}/storage)
endif()

include_directories(
    ${CMAKE_SOURCE_DIR}
    ${OPENSSL_INCLUDE_DIR}
    ${SQLITE3_INCLUDE_DIR}
)

set(ENGINE_SRCS  engine/matching_engine.cpp)
set(DEGRADATION_SRCS
    engine/degradation/DegradationFeatureExtractor.cpp
    engine/degradation/JointDistributionTracker.cpp
    engine/degradation/RegimeShiftDetector.cpp
)
set(PERF_SRCS
    engine/perf/PerfSampler.cpp
)
set(INFRA_SRCS
    infra/post_processor.cpp
    infra/spike_classifier.cpp
    infra/spike_detector.cpp
    infra/metrics_aggregator.cpp
    infra/binary_log.cpp
    infra/replay_engine.cpp
    infra/itch_order_replay.cpp
    infra/env_validator.cpp
    infra/calibrated_clock.cpp
    infra/experiment_runner.cpp
)
set(STORAGE_SRCS storage/db.cpp)

add_executable(experiment_runner
    ${ENGINE_SRCS}
    ${DEGRADATION_SRCS}
    ${PERF_SRCS}
    ${INFRA_SRCS}
    ${STORAGE_SRCS}
    main.cpp
)
target_link_libraries(experiment_runner
    Threads::Threads
    ${OPENSSL_LIBRARIES}
    ${SQLITE3_LIB}
)
set_target_properties(experiment_runner PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_executable(book_invariants
    ${ENGINE_SRCS}
    ${DEGRADATION_SRCS}
    tests/correctness/book_invariants.cpp
)
target_link_libraries(book_invariants Threads::Threads)
set_target_properties(book_invariants PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/correctness)

add_executable(cancel_map_test
    tests/correctness/cancel_map_test.cpp
)
target_link_libraries(cancel_map_test Threads::Threads)
set_target_properties(cancel_map_test PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/correctness)

add_executable(replay_exact
    ${ENGINE_SRCS}
    ${DEGRADATION_SRCS}
    infra/binary_log.cpp
    tests/correctness/replay_exact.cpp
)
target_link_libraries(replay_exact Threads::Threads ${OPENSSL_LIBRARIES})
set_target_properties(replay_exact PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/correctness)

add_executable(throughput_bench
    ${ENGINE_SRCS}
    ${DEGRADATION_SRCS}
    tests/performance/throughput_bench.cpp
)
target_link_libraries(throughput_bench Threads::Threads)
set_target_properties(throughput_bench PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/performance)

add_executable(latency_bench
    ${ENGINE_SRCS}
    ${DEGRADATION_SRCS}
    ${PERF_SRCS}
    infra/post_processor.cpp
    tests/performance/latency_bench.cpp
)
target_link_libraries(latency_bench Threads::Threads)
set_target_properties(latency_bench PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/performance)

add_executable(packet_boundary_bench
    ${ENGINE_SRCS}
    ${DEGRADATION_SRCS}
    ${PERF_SRCS}
    tests/performance/packet_boundary_bench.cpp
)
target_link_libraries(packet_boundary_bench Threads::Threads)
set_target_properties(packet_boundary_bench PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/performance)

add_executable(ultra_low_latency_bench
    tests/performance/ultra_low_latency_bench.cpp
)
target_link_libraries(ultra_low_latency_bench Threads::Threads)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ultra_low_latency_bench PRIVATE
        -Ofast
        -march=native
        -mavx2
        -flto
        -fno-exceptions
        -fno-rtti
        -fomit-frame-pointer
    )
    target_link_options(ultra_low_latency_bench PRIVATE -flto)
endif()
set_target_properties(ultra_low_latency_bench PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/performance)

add_executable(journal_round_trip
    tests/correctness/journal_round_trip.cpp
)
target_link_libraries(journal_round_trip Threads::Threads)
set_target_properties(journal_round_trip PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/correctness)

add_executable(market_replay_scale_bench
    tests/performance/market_replay_scale_bench.cpp
)
target_link_libraries(market_replay_scale_bench Threads::Threads)
set_target_properties(market_replay_scale_bench PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/performance)

add_executable(latency_regression_checker
    ci/LatencyRegressionChecker.cpp
)
set_target_properties(latency_regression_checker PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/ci)

add_executable(recovery_protocol_test
    tests/correctness/recovery_protocol_test.cpp
)
target_link_libraries(recovery_protocol_test Threads::Threads)
set_target_properties(recovery_protocol_test PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/tests/correctness)
