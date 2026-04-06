#include "binary_log.h"
#include <openssl/evp.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <cstring>
#include <sstream>
#include <iomanip>
#include <stdexcept>

bool BinaryLog::open(const std::string& path, uint64_t initial_capacity) {
    fd_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd_ < 0) return false;

    capacity_  = initial_capacity;
    write_pos_ = 0;

    if (ftruncate(fd_, (off_t)capacity_) != 0) {
        ::close(fd_);
        fd_ = -1;
        return false;
    }

    mapped_ = (uint8_t*)mmap(nullptr, capacity_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (mapped_ == MAP_FAILED) {
        mapped_ = nullptr;
        ::close(fd_);
        fd_ = -1;
        return false;
    }
    return true;
}

void BinaryLog::extend() {
    uint64_t new_cap = capacity_ * 2;
    munmap(mapped_, capacity_);
    if (ftruncate(fd_, (off_t)new_cap) != 0) {
        // Extend failed; continue with old capacity
    }
    capacity_ = new_cap;
    mapped_ = (uint8_t*)mmap(nullptr, capacity_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (mapped_ == MAP_FAILED) {
        mapped_ = nullptr;
    }
}

void BinaryLog::append(const FillRecord& fill) {
    if (write_pos_ + sizeof(FillRecord) >= capacity_) {
        extend();
    }
    memcpy(mapped_ + write_pos_, &fill, sizeof(FillRecord));
    write_pos_ += sizeof(FillRecord);
}

std::string BinaryLog::sha256() const {
    if (!mapped_ || write_pos_ == 0) return "";

    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    EVP_DigestUpdate(ctx, mapped_, write_pos_);

    uint8_t     hash[32];
    unsigned int len = 32;
    EVP_DigestFinal_ex(ctx, hash, &len);
    EVP_MD_CTX_free(ctx);

    std::ostringstream ss;
    for (int i = 0; i < 32; i++)
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    return ss.str();
}

void BinaryLog::close() {
    if (mapped_) {
        // Truncate file to actual written size
        if (fd_ >= 0) {
            int rc = ftruncate(fd_, (off_t)write_pos_);
            (void)rc; // non-critical: best-effort trim; ignore failure
        }
        munmap(mapped_, capacity_);
        mapped_ = nullptr;
    }
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}
