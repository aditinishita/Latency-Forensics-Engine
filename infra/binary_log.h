#pragma once
#include "../engine/core/ring_buffer.h"
#include <cstdint>
#include <string>

// BinaryLog: append-only mmap'd file for fill records.
// SHA-256 computed after run completes.
// Identical hashes across same-seed runs prove determinism.
class BinaryLog {
public:
    int      fd_;         // POSIX file descriptor
    uint8_t* mapped_;     // mmap'd write region
    uint64_t write_pos_;  // current write offset in bytes
    uint64_t capacity_;   // current mmap'd region size

    BinaryLog() : fd_(-1), mapped_(nullptr), write_pos_(0), capacity_(0) {}

    bool open(const std::string& path, uint64_t initial_capacity = 64 * 1024 * 1024);
    void append(const FillRecord& fill);
    std::string sha256() const;
    void close();

private:
    void extend();
};
