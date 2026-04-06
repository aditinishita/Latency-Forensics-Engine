// latency_bench.cpp — measures per-order latency percentiles with RecordingProbe.
#include "../../engine/matching_engine.h"
#include "../../engine/order_generator.h"
#include "../../engine/core/timing.h"
#include "../../infra/post_processor.h"
#include <cstdio>

int main() {
    const uint32_t N       = 2000000;
    const uint64_t SEED    = 42;
    const double   TSC_GHZ = calibrate_tsc_ghz();

    printf("=== latency_bench ===\n");
    printf("TSC = %.3f GHz, N = %u\n", TSC_GHZ, N);

    auto* orders  = new Order[N];
    auto* records = new PackedLatencyRecord[N];
    auto* spikes  = new SpikeEvent[100000];

    OrderGenerator gen;
    gen.init(SEED, 0.20, 50.0, 10000);
    gen.generate(orders, N);

    uint64_t thresh = (uint64_t)(500.0 * TSC_GHZ);
    MatchingEngine<RecordingProbe> eng;
    eng.init(N, 0.20, TSC_GHZ, thresh, records, spikes, 8500);
    RunStats rs = eng.run(orders);
    eng.destroy();

    PostProcessor pp;
    pp.init(records, N, TSC_GHZ);
    LatencyStats stats = pp.compute_percentiles();

    printf("p50  : %llu ns\n",  (unsigned long long)stats.p50_ns);
    printf("p90  : %llu ns\n",  (unsigned long long)stats.p90_ns);
    printf("p99  : %llu ns\n",  (unsigned long long)stats.p99_ns);
    printf("p999 : %llu ns\n",  (unsigned long long)stats.p999_ns);
    printf("max  : %llu ns\n",  (unsigned long long)stats.max_ns);
    printf("spikes: %u\n",      rs.spike_count);
    printf("stability: %.2f\n", stats.stability_ratio);

    delete[] orders; delete[] records; delete[] spikes;
    return 0;
}
