#include "execution_router.hpp"
#include <iostream>
#include <vector>
#include <chrono>
#include <random>
#include <cassert>

using namespace std;


void generate_test_stream(vector<FastOrder>& stream, ExecutionRouter& router) {
    mt19937 gen(42);
    uniform_int_distribution<uint32_t> price_dist(9900, 10100);
    uniform_int_distribution<uint32_t> qty_dist(10, 100);
    uniform_int_distribution<uint8_t> side_dist(0, 1);
    uniform_int_distribution<uint8_t> type_dist(0, 10);

    for (uint64_t i = 1; i <= 100000; ++i) {
        FastOrder o{};
        o.id = i;
        o.price = price_dist(gen);
        o.qty = qty_dist(gen);
        o.side = side_dist(gen);
        o.payload_id = 0;

        uint8_t r = type_dist(gen);
        if (r < 6) {
            o.type = OrderType::Limit;
        } else if (r == 6) {
            o.type = OrderType::Market;
        } else if (r == 7) {
            o.type = OrderType::IOC;
        } else if (r == 8) {
            o.type = OrderType::FOK;
        } else if (r == 9) {
            o.type = OrderType::Iceberg;
            o.payload_id = i;
            ExtendedOrderPayload p{};
            p.disclosed_qty = o.qty / 5 + 1;
            router.set_payload(o.payload_id, p);
        } else {
            o.type = OrderType::StopMarket;
            o.payload_id = i;
            ExtendedOrderPayload p{};
            p.stop_price = o.price + (o.side == 0 ? -10 : 10);
            router.set_payload(o.payload_id, p);
        }

        stream.push_back(o);
    }
}

int main() {
    cout << "=== Loading Ultimate Microstructure Engine ===" << endl;

    ObjectPool<OrderNode> pool(200000);
    OrderBook book(pool);
    ExecutionRouter router(book);

    vector<FastOrder> stream;
    generate_test_stream(stream, router);
    cout << "Generated " << stream.size() << " orders." << endl;

    cout << "Benchmarking..." << endl;

    auto t1 = chrono::high_resolution_clock::now();
    uint32_t count = 0;

    for(auto& o : stream) {
        router.on_order(o);
        count++;
    }

    auto t2 = chrono::high_resolution_clock::now();
    auto diff = chrono::duration_cast<chrono::nanoseconds>(t2 - t1).count();

    double sec = diff / 1e9;
    double thr = count / sec;
    double avg_ns = diff / (double)count;

    cout << "=== Benchmark Results ===" << endl;
    cout << "Orders Processed: " << count << endl;
    cout << "Total Time:       " << sec << " s" << endl;
    cout << "Avg Latency:      " << avg_ns << " ns / order" << endl;
    cout << "Throughput:       " << (uint32_t)thr << " msg/sec" << endl;
    cout << "=========================" << endl;

    return 0;
}
