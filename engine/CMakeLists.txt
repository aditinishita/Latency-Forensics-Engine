add_library(engine STATIC matching_engine.cpp)
target_include_directories(engine PUBLIC ${CMAKE_SOURCE_DIR})
