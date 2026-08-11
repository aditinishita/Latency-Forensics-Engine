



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

    uint32_t map_cap = 1;
    while (map_cap < (uint32_t)(n * 0.20 * 3 + 1)) map_cap <<= 1;
    if (map_cap < 4096) map_cap = 4096;
    cmap.init(map_cap);

    static char storage[sizeof(FIFOOrderBook)];
    *book = new (storage) FIFOOrderBook(pool, cmap, 8500);
}


static void test_simple_fill() {
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);


    Order sell{1, 10050, 100, 1, 0, 0};
    book->add_limit(sell);

    CHECK(book->best_ask_price() == 10050, "best ask after resting sell");
    CHECK(pool.remaining() == 9999, "pool used one node after resting sell");


    Order buy{2, 10050, 100, 0, 0, 0};
    FillResult fr = book->match_canonical(buy);

    CHECK(fr.fill_count == 1,     "simple fill: fill_count == 1");
    CHECK(fr.total_fill_qty == 100, "simple fill: qty == 100");
    CHECK(pool.remaining() == 10000, "pool restored after fill");

    pool.destroy(); cmap.destroy();
    printf("test_simple_fill: %s\n", g_fail == 0 ? "PASS" : "FAIL");
}


static void test_fifo_within_level() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);


    Order s3{3, 10000, 50, 1, 0, 0};
    Order s4{4, 10000, 50, 1, 0, 0};
    Order s5{5, 10000, 50, 1, 0, 0};
    book->add_limit(s3);
    book->add_limit(s4);
    book->add_limit(s5);


    Order buy1{10, 10000, 50, 0, 0, 0};
    FillResult fr1 = book->match_canonical(buy1);
    CHECK(fr1.fill_count == 1, "FIFO: first fill");
    CHECK(fr1.total_fill_qty == 50, "FIFO: first fill qty 50");


    Order buy2{11, 10000, 50, 0, 0, 0};
    FillResult fr2 = book->match_canonical(buy2);
    CHECK(fr2.fill_count == 1, "FIFO: second fill");


    Order buy3{12, 10000, 50, 0, 0, 0};
    FillResult fr3 = book->match_canonical(buy3);
    CHECK(fr3.fill_count == 1, "FIFO: third fill");


    CHECK(pool.remaining() == 10000, "FIFO: pool fully restored");

    pool.destroy(); cmap.destroy();
    printf("test_fifo_within_level: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}


static void test_price_priority() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);


    Order s1{1, 10050, 20, 1, 0, 0};
    Order s2{2, 10040, 20, 1, 0, 0};
    Order s3{3, 10060, 20, 1, 0, 0};
    book->add_limit(s1);
    book->add_limit(s2);
    book->add_limit(s3);


    CHECK(book->best_ask_price() == 10040, "price priority: best ask = 10040");


    Order buy{10, 10060, 20, 0, 0, 0};
    FillResult fr = book->match_canonical(buy);
    CHECK(fr.fill_count == 1, "price priority: fill at best ask");


    CHECK(book->best_ask_price() == 10050, "price priority: next best = 10050");

    pool.destroy(); cmap.destroy();
    printf("test_price_priority: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}


static void test_cancel() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    Order s1{1, 10000, 100, 1, 0, 0};
    Order s2{2, 10000, 200, 1, 0, 0};
    book->add_limit(s1);
    book->add_limit(s2);

    CHECK(pool.remaining() == 9998, "cancel: two nodes allocated");


    Order cancel1{1, 0, 0, 0, 1, 0};
    book->cancel(cancel1);
    CHECK(pool.remaining() == 9999, "cancel: one node freed after cancel");


    Order cancel_bad{999, 0, 0, 0, 1, 0};
    book->cancel(cancel_bad);
    CHECK(pool.remaining() == 9999, "cancel: no change for nonexistent");


    Order buy{10, 10000, 200, 0, 0, 0};
    FillResult fr = book->match_canonical(buy);
    CHECK(fr.fill_count == 1, "cancel: fill after cancel");
    CHECK(fr.total_fill_qty == 200, "cancel: correct fill qty after cancel");

    pool.destroy(); cmap.destroy();
    printf("test_cancel: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}


static void test_partial_fill() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);


    Order sell{1, 10000, 100, 1, 0, 0};
    book->add_limit(sell);


    Order buy{2, 10000, 150, 0, 0, 0};
    FillResult fr = book->match_canonical(buy);


    CHECK(fr.total_fill_qty == 100, "partial fill: qty filled = 100");
    CHECK(fr.fill_count == 1,       "partial fill: fill_count = 1");


    CHECK(book->best_bid_price() == 10000, "partial fill: residual rests as bid");

    pool.destroy(); cmap.destroy();
    printf("test_partial_fill: %s\n", g_fail == fail_before ? "PASS" : "FAIL");
}


static void test_level_clearance() {
    int fail_before = g_fail;
    NodePool pool; CancelMap cmap; FIFOOrderBook* book;
    make_book(pool, cmap, &book);

    Order s1{1, 10000, 10, 1, 0, 0};
    Order s2{2, 10010, 10, 1, 0, 0};
    book->add_limit(s1);
    book->add_limit(s2);
    CHECK(book->best_ask_price() == 10000, "level clearance: initial best ask");


    Order buy{3, 10010, 10, 0, 0, 0};
    book->match_canonical(buy);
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
