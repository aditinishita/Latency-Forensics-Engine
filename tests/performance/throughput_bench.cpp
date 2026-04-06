// throughput_bench.cpp — measures raw engine throughput with NullProbe.
#include "../../engine/matching_engine.h"
#include "../../engine/order_generator.h"
#include "../../engine/core/timing.h"
#include <cstdio>
#include <ctime>

int main() {
    const uint32_t N       = 2000000;
    const uint64_t SEED    = 42;
    const double   TSC_GHZ = calibrate_tsc_ghz();

    printf("=== throughput_bench ===\n");
    printf("TSC = %.3f GHz, N = %u\n", TSC_GHZ, N);

    auto* orders = new Order[N];
    OrderGenerator gen;
    gen.init(SEED, 0.20, 50.0, 10000);
    gen.generate(orders, N);

    MatchingEngine<NullProbe> eng;
    eng.init(N, 0.20, TSC_GHZ, 0, nullptr, nullptr, 8500);

    uint64_t t0 = tsc_now();
    RunStats rs = eng.run(orders);
    uint64_t t1 = tsc_now();

    double elapsed_sec = (double)(t1 - t0) / (TSC_GHZ * 1e9);
    double ops_per_sec = (double)N / elapsed_sec;

    printf("Elapsed   : %.3f ms\n", elapsed_sec * 1000.0);
    printf("Throughput: %.0f orders/sec\n", ops_per_sec);
    printf("Avg ns/op : %.1f ns\n", elapsed_sec * 1e9 / N);

    eng.destroy();
    delete[] orders;
    return 0;
}
