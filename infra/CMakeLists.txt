add_library(infra STATIC
    post_processor.cpp
    spike_classifier.cpp
    spike_detector.cpp
    metrics_aggregator.cpp
    binary_log.cpp
    replay_engine.cpp
    itch_order_replay.cpp
    env_validator.cpp
    calibrated_clock.cpp
    experiment_runner.cpp
)
target_include_directories(infra PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(infra PUBLIC storage OpenSSL::Crypto)
