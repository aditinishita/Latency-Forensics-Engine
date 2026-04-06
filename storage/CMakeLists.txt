add_library(storage STATIC db.cpp)
target_include_directories(storage PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(storage PUBLIC ${SQLITE3_LIB})
