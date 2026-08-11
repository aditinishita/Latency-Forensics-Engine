#pragma once
#include "event_journal.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>













struct JournalFrame {
    uint64_t         seq;
    JournalEventType type;
    uint16_t         payload_size;
    uint8_t          payload[256];
    uint32_t         stored_crc;
    uint32_t         computed_crc;
    bool             crc_ok;
};

class JournalReader {
public:
    FILE*    file_     = nullptr;
    uint64_t frames_ok_    = 0;
    uint64_t frames_bad_   = 0;
    uint64_t seq_expected_ = 0;

    bool open(const char* path) {
        file_ = fopen(path, "rb");
        if (!file_) return false;
        frames_ok_    = 0;
        frames_bad_   = 0;
        seq_expected_ = 0;
        return true;
    }

    void close() {
        if (file_) { fclose(file_); file_ = nullptr; }
    }

    void rewind() {
        if (file_) { fseek(file_, 0, SEEK_SET); seq_expected_ = 0; }
    }


    bool read_next(JournalFrame& out) {
        if (!file_) return false;

        uint8_t hdr[JOURNAL_HDR_SIZE];
        size_t n = fread(hdr, 1, JOURNAL_HDR_SIZE, file_);
        if (n == 0) return false;
        if (n < JOURNAL_HDR_SIZE) { frames_bad_++; return false; }


        uint32_t magic = 0;
        memcpy(&magic, hdr, 4);
        if (magic != JOURNAL_MAGIC) { frames_bad_++; return false; }


        memcpy(&out.seq,          hdr + 4,  8);
        out.type         = (JournalEventType)(hdr[12]);
        memcpy(&out.payload_size, hdr + 13, 2);

        if (out.payload_size > sizeof(out.payload)) {
            frames_bad_++;
            return false;
        }


        n = fread(out.payload, 1, out.payload_size, file_);
        if (n < out.payload_size) { frames_bad_++; return false; }


        n = fread(&out.stored_crc, 1, 4, file_);
        if (n < 4) { frames_bad_++; return false; }


        uint8_t full[JOURNAL_HDR_SIZE + 256];
        memcpy(full,                      hdr,          JOURNAL_HDR_SIZE);
        memcpy(full + JOURNAL_HDR_SIZE,   out.payload,  out.payload_size);
        out.computed_crc = crc32_update(0, full, JOURNAL_HDR_SIZE + out.payload_size);
        out.crc_ok = (out.stored_crc == out.computed_crc);

        if (!out.crc_ok) frames_bad_++;
        else             frames_ok_++;

        return true;
    }



    bool seek_to(uint64_t target_seq) {
        rewind();
        JournalFrame f;
        while (read_next(f)) {
            if (!f.crc_ok) continue;
            if (f.seq >= target_seq) {

                long frame_size = JOURNAL_HDR_SIZE + f.payload_size + 4;
                fseek(file_, -frame_size, SEEK_CUR);
                frames_ok_--;
                return true;
            }
        }
        return false;
    }

    void print_stats() const {
        printf("Journal: %llu frames OK, %llu frames BAD\n",
            (unsigned long long)frames_ok_,
            (unsigned long long)frames_bad_);
    }


    template<typename T>
    static const T& payload_as(const JournalFrame& f) {
        return *reinterpret_cast<const T*>(f.payload);
    }
};
