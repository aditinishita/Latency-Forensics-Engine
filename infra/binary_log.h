#pragma once
#include "../engine/core/ring_buffer.h"
#include <cstdint>
#include <string>




class BinaryLog {
public:
    int      fd_;
    uint8_t* mapped_;
    uint64_t write_pos_;
    uint64_t capacity_;

    BinaryLog() : fd_(-1), mapped_(nullptr), write_pos_(0), capacity_(0) {}

    bool open(const std::string& path, uint64_t initial_capacity = 64 * 1024 * 1024);
    void append(const FillRecord& fill);
    std::string sha256() const;
    void close();

private:
    void extend();
};
