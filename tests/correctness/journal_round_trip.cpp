



#include "../../infra/event_journal.h"
#include "../../infra/journal_reader.h"
#include <cstdio>
#include <cstdlib>
#include <cassert>

static const char* TEST_PATH = "/tmp/lf_journal_rt.bin";
static const uint32_t N      = 500000;

#define CHECK(cond, msg) \
    do { if (!(cond)) { printf("FAIL: %s\n", msg); return 1; } } while(0)

int main() {
    printf("=== journal_round_trip ===\n");


    {
        EventJournal jnl;
        CHECK(jnl.open(TEST_PATH), "open journal for writing");

        for (uint32_t i = 0; i < N; i++) {
            switch (i % 4) {
                case 0: jnl.write_order_new(i + 1, 10000 + (i % 100), 50, i & 1); break;
                case 1: jnl.write_cancel(i);              break;
                case 2: jnl.write_fill(i+1, i, 10050, 25, 0); break;
                case 3: jnl.write_regime_change(i % 7);  break;
            }
        }
        jnl.close();
        printf("Wrote %u events to %s\n", N, TEST_PATH);
    }


    {
        JournalReader rdr;
        CHECK(rdr.open(TEST_PATH), "open journal for reading");

        uint64_t count_ok  = 0;
        uint64_t count_bad = 0;
        uint64_t prev_seq  = UINT64_MAX;

        JournalFrame frame;
        while (rdr.read_next(frame)) {
            if (!frame.crc_ok) { count_bad++; continue; }


            if (prev_seq != UINT64_MAX) {
                CHECK(frame.seq == prev_seq + 1, "monotone seq numbers");
            }
            prev_seq = frame.seq;


            if (frame.seq == 0) {
                CHECK(frame.type == JournalEventType::ORDER_NEW, "seq0 type ORDER_NEW");
                const auto& e = JournalReader::payload_as<JE_OrderNew>(frame);
                CHECK(e.order_id == 1,     "seq0 order_id == 1");
                CHECK(e.price    == 10000, "seq0 price == 10000");
                CHECK(e.qty      == 50,    "seq0 qty == 50");
                CHECK(e.side     == 0,     "seq0 side == buy");
            }

            count_ok++;
        }

        rdr.print_stats();
        rdr.close();

        CHECK(count_bad == 0, "zero CRC failures");
        CHECK(count_ok  == N, "all N frames recovered");
        printf("Verified %llu frames, 0 CRC errors\n", (unsigned long long)count_ok);
    }


    {
        JournalReader rdr;
        CHECK(rdr.open(TEST_PATH), "open for seek test");

        uint64_t target = N / 2;
        CHECK(rdr.seek_to(target), "seek_to(N/2) succeeds");

        JournalFrame frame;
        bool found = rdr.read_next(frame);
        CHECK(found, "read after seek_to");
        CHECK(frame.crc_ok, "frame after seek has good CRC");
        CHECK(frame.seq == target, "frame seq matches target");

        rdr.close();
        printf("seek_to(%llu): PASS\n", (unsigned long long)target);
    }

    remove(TEST_PATH);

    printf("\n--- Results: journal_round_trip PASS ---\n");
    return 0;
}
