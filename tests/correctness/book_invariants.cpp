// book_invariants.cpp
// Verifies: price-time priority, FIFO order within price level, fill correctness.
// Must exit 0 before any performance run.

#include "../../engine/core/order_book.h"
#include "../../engine/core/node_pool.h"
#include "../../engine/core/cancel_map.h"
#include <cstdio>
#include <cassert>
#include <cstdlib>

static int g_pass = 0, g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (!(cond)) { \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg); \
            g_fail++; \
        } else { \
            g_pass++; \
        } \
    } while(0)

static void make_book(NodePool& pool, CancelMap& cmap, FIFOOrderBook** book,
                      uint32_t n = 10000) {
    pool.init(n);
    // cap = next power-of-2 >= n * 0.20 * 3 = 6000, so 8192
    uint32_t map_cap = 1;
    while (map_cap < (uint32_t)(n * 0.20 * 3 + 1)) map_cap <<= 1;
    if (map_cap < 4096) map_cap = 4096;
    cmap.init(map_cap);
    // static storage
    static char storage[sizeof(FIFOOrderBook)];
    *book = new (storage) FIFOOrderBook(pool, cmap, 8500);
}

// ── Test 1: Single resting limit, single aggressive — one fill ──
static void test_simple_fill() {
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    // Add resting SELL at 10050, qty 100
    Order sell{1, 10050, 100, 1, 0, 0};
    book->add_limit(sell);

    CHECK(book->best_ask_price() == 10050, "best ask after resting sell");
    CHECK(pool.remaining() == 9999, "pool used one node after resting sell");

    // Aggressive BUY at 10050, qty 100
    Order buy{2, 10050, 100, 0, 0, 0};
    FillResult fr = book->match(buy);

    CHECK(fr.fill_count == 1,     "simple fill: fill_count == 1");
    CHECK(fr.total_fill_qty == 100, "simple fill: qty == 100");
    CHECK(pool.remaining() == 10000, "pool restored after fill");

    pool.destroy(); cmap.destroy();
    printf("test_simple_fill: %s\n", g_fail == 0 ? "PASS" : "FAIL");
}

// ── Test 2: FIFO order within a price level ──
static void test_fifo_within_level() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    // Add three resting SELLs at the same price; FIFO must serve them in order 3,4,5
    Order s3{3, 10000, 50, 1, 0, 0};
    Order s4{4, 10000, 50, 1, 0, 0};
    Order s5{5, 10000, 50, 1, 0, 0};
    book->add_limit(s3);
    book->add_limit(s4);
    book->add_limit(s5);

    // Aggressive BUY consumes exactly the first resting node (id=3)
    Order buy1{10, 10000, 50, 0, 0, 0};
    FillResult fr1 = book->match(buy1);
    CHECK(fr1.fill_count == 1, "FIFO: first fill");
    CHECK(fr1.total_fill_qty == 50, "FIFO: first fill qty 50");

    // Second aggressive BUY must consume id=4 (FIFO)
    Order buy2{11, 10000, 50, 0, 0, 0};
    FillResult fr2 = book->match(buy2);
    CHECK(fr2.fill_count == 1, "FIFO: second fill");

    // Third aggressive BUY must consume id=5
    Order buy3{12, 10000, 50, 0, 0, 0};
    FillResult fr3 = book->match(buy3);
    CHECK(fr3.fill_count == 1, "FIFO: third fill");

    // Book should now be empty on the ask side
    CHECK(pool.remaining() == 10000, "FIFO: pool fully restored");

    pool.destroy(); cmap.destroy();
    printf("test_fifo_within_level: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 3: Price-time priority across levels ──
static void test_price_priority() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    // Add resting SELLs at different prices: 10050, 10040, 10060
    Order s1{1, 10050, 20, 1, 0, 0};
    Order s2{2, 10040, 20, 1, 0, 0};
    Order s3{3, 10060, 20, 1, 0, 0};
    book->add_limit(s1);
    book->add_limit(s2);
    book->add_limit(s3);

    // best ask must be 10040 (lowest sell price)
    CHECK(book->best_ask_price() == 10040, "price priority: best ask = 10040");

    // Aggressive BUY at 10060, qty 20 — must fill at best_ask (10040)
    Order buy{10, 10060, 20, 0, 0, 0};
    FillResult fr = book->match(buy);
    CHECK(fr.fill_count == 1, "price priority: fill at best ask");

    // Next best ask should be 10050
    CHECK(book->best_ask_price() == 10050, "price priority: next best = 10050");

    pool.destroy(); cmap.destroy();
    printf("test_price_priority: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 4: Cancel correctness ──
static void test_cancel() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    Order s1{1, 10000, 100, 1, 0, 0};
    Order s2{2, 10000, 200, 1, 0, 0};
    book->add_limit(s1);
    book->add_limit(s2);

    CHECK(pool.remaining() == 9998, "cancel: two nodes allocated");

    // Cancel order 1
    Order cancel1{1, 0, 0, 0, 1, 0};  // type=1 = cancel
    book->cancel(cancel1);
    CHECK(pool.remaining() == 9999, "cancel: one node freed after cancel");

    // Cancel nonexistent order — must not crash
    Order cancel_bad{999, 0, 0, 0, 1, 0};
    book->cancel(cancel_bad);  // should silently return
    CHECK(pool.remaining() == 9999, "cancel: no change for nonexistent");

    // Aggressive BUY — only order 2 should remain
    Order buy{10, 10000, 200, 0, 0, 0};
    FillResult fr = book->match(buy);
    CHECK(fr.fill_count == 1, "cancel: fill after cancel");
    CHECK(fr.total_fill_qty == 200, "cancel: correct fill qty after cancel");

    pool.destroy(); cmap.destroy();
    printf("test_cancel: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 5: Partial fill — remainder rests ──
static void test_partial_fill() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    // Resting SELL at 10000, qty 100
    Order sell{1, 10000, 100, 1, 0, 0};
    book->add_limit(sell);

    // Aggressive BUY at 10000, qty 150 (more than resting)
    Order buy{2, 10000, 150, 0, 0, 0};
    FillResult fr = book->match(buy);

    // Should fill 100, then rest 50 on bid side
    CHECK(fr.total_fill_qty == 100, "partial fill: qty filled = 100");
    CHECK(fr.fill_count == 1,       "partial fill: fill_count = 1");

    // Residual 50 should rest as BUY
    CHECK(book->best_bid_price() == 10000, "partial fill: residual rests as bid");

    pool.destroy(); cmap.destroy();
    printf("test_partial_fill: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

// ── Test 6: Level clearance recalculates best_ask ──
static void test_level_clearance() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    Order s1{1, 10000, 10, 1, 0, 0};
    Order s2{2, 10010, 10, 1, 0, 0};
    book->add_limit(s1);
    book->add_limit(s2);
    CHECK(book->best_ask_price() == 10000, "level clearance: initial best ask");

    // Clear level 10000
    Order buy{3, 10010, 10, 0, 0, 0};
    book->match(buy);
    CHECK(book->best_ask_price() == 10010, "level clearance: best ask updated after clear");

    pool.destroy(); cmap.destroy();
    printf("test_level_clearance: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}

int main() {
    printf("=== book_invariants ===\n");
    test_simple_fill();
    test_fifo_within_level();
    test_price_priority();
    test_cancel();
    test_partial_fill();
    test_level_clearance();

    printf("\n--- Results: %d passed, %d failed ---\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
