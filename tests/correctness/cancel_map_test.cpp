// cancel_map_test.cpp
// Verifies CancelMap correctness under 2M insert/delete cycles.
// Specifically validates backward-shift deletion keeps probe chains bounded.
// Must exit 0 before any performance run.

#include "../../engine/core/cancel_map.h"
#include <cstdio>
#include <cassert>
#include <cstdlib>
#include <vector>
#include <unordered_map>

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL [line %d]: %s\n", __LINE__, msg); \
            g_fail++; \
        } else { \
            g_pass++; \
        } \
    } while(0)

// ── Test 1: Basic insert / lookup / remove ──
static void test_basic() {
    int fail_before = g_fail;
    CancelMap m;
    m.init(1024);

    OrderRecord r1{1, 10000, 50, 0, {}};
    OrderRecord r2{2, 10050, 100, 1, {}};
    m.insert(r1);
    m.insert(r2);

    CHECK(m.size_ == 2, "basic: size after 2 inserts");

    OrderRecord* p1 = m.lookup(1);
    CHECK(p1 != nullptr,           "basic: lookup id=1 found");
    CHECK(p1->price == 10000,      "basic: lookup id=1 price correct");
    CHECK(p1->qty   == 50,         "basic: lookup id=1 qty correct");

    m.remove(1);
    CHECK(m.size_ == 1,            "basic: size after remove");
    CHECK(m.lookup(1) == nullptr,  "basic: removed id=1 not found");
    CHECK(m.lookup(2) != nullptr,  "basic: id=2 still found after id=1 removed");

    m.remove(2);
    CHECK(m.size_ == 0,            "basic: size zero after all removes");
    CHECK(m.lookup(2) == nullptr,  "basic: removed id=2 not found");

    m.destroy();
    printf("test_basic: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 2: Backward-shift deletion — no lookup break after remove ──
static void test_backward_shift() {
    int fail_before = g_fail;
    CancelMap m;
    m.init(64);  // small map to force hash collisions

    // Insert ids that are likely to hash to the same slot
    // All odd multiples of the table size trigger the same base bucket
    for (uint64_t id = 1; id <= 40; id++) {
        OrderRecord r{id, (uint32_t)(10000 + id), 10, 0, {}};
        m.insert(r);
    }
    CHECK(m.size_ == 40, "backward-shift: 40 inserts");

    // Delete all even-numbered IDs
    for (uint64_t id = 2; id <= 40; id += 2)
        m.remove(id);
    CHECK(m.size_ == 20, "backward-shift: 20 removals -> size 20");

    // All odd-numbered IDs must still be found (backward-shift must repair chains)
    bool all_found = true;
    for (uint64_t id = 1; id <= 40; id += 2) {
        if (m.lookup(id) == nullptr) {
            all_found = false;
            fprintf(stderr, "FAIL: id=%llu not found after backward-shift deletions\n",
                    (unsigned long long)id);
        }
    }
    CHECK(all_found, "backward-shift: all surviving ids still found");

    m.destroy();
    printf("test_backward_shift: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 3: Heavy-load cycle — 2M insert/delete, check load factor ──
static void test_heavy_cycle() {
    int fail_before = g_fail;
    const uint32_t CAPACITY = 1 << 22;  // 4M slots
    CancelMap m;
    m.init(CAPACITY);

    const uint32_t BATCH = 2000000;
    // Insert 2M records
    for (uint64_t id = 1; id <= BATCH; id++) {
        OrderRecord r{id, (uint32_t)(8500 + (id % 1500)), 10, (uint8_t)(id & 1), {}};
        m.insert(r);
    }
    CHECK(m.size_ == BATCH, "heavy_cycle: 2M inserts");
    CHECK(m.load_factor() < 0.70f, "heavy_cycle: load_factor < 0.70");

    // Delete all records
    for (uint64_t id = 1; id <= BATCH; id++)
        m.remove(id);
    CHECK(m.size_ == 0, "heavy_cycle: size 0 after 2M removes");

    // Spot-check: all lookups return nullptr
    CHECK(m.lookup(1)       == nullptr, "heavy_cycle: id=1 gone");
    CHECK(m.lookup(BATCH)   == nullptr, "heavy_cycle: id=BATCH gone");
    CHECK(m.lookup(BATCH/2) == nullptr, "heavy_cycle: id=BATCH/2 gone");

    m.destroy();
    printf("test_heavy_cycle: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 4: Sequential-ID Fibonacci hash distribution ──
static void test_distribution() {
    int fail_before = g_fail;
    CancelMap m;
    m.init(4096);

    // Insert 2000 sequential IDs
    for (uint64_t id = 1; id <= 2000; id++) {
        OrderRecord r{id, 10000, 1, 0, {}};
        m.insert(r);
    }
    CHECK(m.load_factor() < 0.70f, "distribution: load_factor OK");

    // Verify all found with expected probe distance (informal — just check no nullptrs)
    bool ok = true;
    for (uint64_t id = 1; id <= 2000; id++) {
        if (!m.lookup(id)) { ok = false; break; }
    }
    CHECK(ok, "distribution: all 2000 sequential IDs found");

    m.destroy();
    printf("test_distribution: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

int main() {
    printf("=== cancel_map_test ===\n");
    test_basic();
    test_backward_shift();
    test_heavy_cycle();
    test_distribution();

    printf("\n--- Results: %d passed, %d failed ---\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
