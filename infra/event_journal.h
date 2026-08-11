#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

















static constexpr uint32_t JOURNAL_MAGIC     = 0xDEADF00D;
static constexpr uint32_t SNAP_INTERVAL     = 100000;
static constexpr uint32_t JOURNAL_HDR_SIZE  = 4 + 8 + 1 + 2;
static constexpr uint32_t JOURNAL_FRAME_OVERHEAD = JOURNAL_HDR_SIZE + 4;

enum class JournalEventType : uint8_t {
    ORDER_NEW     = 0x01,
    ORDER_CANCEL  = 0x02,
    FILL          = 0x03,
    BOOK_SNAP     = 0x04,
    REGIME_CHANGE = 0x05,
};


#pragma pack(push, 1)

struct JE_OrderNew {
    uint64_t order_id;
    uint32_t price;
    uint32_t qty;
    uint8_t  side;
};
static_assert(sizeof(JE_OrderNew) == 17, "JE_OrderNew size");

struct JE_OrderCancel {
    uint64_t order_id;
};
static_assert(sizeof(JE_OrderCancel) == 8);

struct JE_Fill {
    uint64_t aggressive_id;
    uint64_t passive_id;
    uint32_t price;
    uint32_t qty;
    uint8_t  side;
};
static_assert(sizeof(JE_Fill) == 25, "JE_Fill size");

struct JE_RegimeChange {
    uint8_t  regime;
};
static_assert(sizeof(JE_RegimeChange) == 1, "JE_RegimeChange size");

#pragma pack(pop)


inline uint32_t crc32_update(uint32_t crc, const uint8_t* data, uint32_t len) {
    crc = ~crc;
    for (uint32_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++)
            crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}


class EventJournal {
public:
    FILE*    file_   = nullptr;
    uint64_t seq_    = 0;
    bool     enabled_= false;

    bool open(const char* path) {
        file_ = fopen(path, "wb");
        if (!file_) return false;
        enabled_ = true;
        seq_     = 0;
        return true;
    }

    void close() {
        if (file_) { fflush(file_); fclose(file_); file_ = nullptr; }
        enabled_ = false;
    }

    bool is_enabled() const { return enabled_; }

    template<typename Payload>
    void write(JournalEventType type, const Payload& payload) {
        if (!enabled_ || !file_) return;

        uint8_t  buf[JOURNAL_HDR_SIZE + sizeof(Payload)];
        uint8_t* p = buf;


        uint32_t magic = JOURNAL_MAGIC;
        memcpy(p, &magic, 4);       p += 4;

        memcpy(p, &seq_, 8);        p += 8;

        *p++ = (uint8_t)type;

        uint16_t sz = (uint16_t)sizeof(Payload);
        memcpy(p, &sz, 2);         p += 2;

        memcpy(p, &payload, sizeof(Payload));

        uint32_t crc = crc32_update(0, buf, sizeof(buf));
        fwrite(buf, 1, sizeof(buf), file_);
        fwrite(&crc, 1, 4, file_);
        seq_++;
    }


    void write_order_new(uint64_t id, uint32_t price, uint32_t qty, uint8_t side) {
        JE_OrderNew e{};
        e.order_id = id; e.price = price; e.qty = qty; e.side = side;
        write(JournalEventType::ORDER_NEW, e);
    }

    void write_cancel(uint64_t id) {
        JE_OrderCancel e{id};
        write(JournalEventType::ORDER_CANCEL, e);
    }

    void write_fill(uint64_t agg_id, uint64_t pass_id,
                    uint32_t price, uint32_t qty, uint8_t side) {
        JE_Fill e{};
        e.aggressive_id = agg_id; e.passive_id = pass_id;
        e.price = price; e.qty = qty; e.side = side;
        write(JournalEventType::FILL, e);
    }

    void write_regime_change(uint8_t regime) {
        JE_RegimeChange e{};
        e.regime = regime;
        write(JournalEventType::REGIME_CHANGE, e);
    }

    void flush() {
        if (file_) fflush(file_);
    }
};
