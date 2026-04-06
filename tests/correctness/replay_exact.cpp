// replay_exact.cpp
// Verifies: two runs with the same seed produce identical fill sequences (SHA-256 match).
// Must exit 0 before any performance run.

#include "../../engine/matching_engine.h"
#include "../../engine/order_generator.h"
#include "../../infra/binary_log.h"
#include <cstdio>
#include <cstring>

static const uint32_t N = 200000;  // 200K orders per run for speed
static const uint64_t SEED = 42;

// Run the engine, drain all fills into a BinaryLog, return SHA-256 hash.
static std::string run_and_hash(const char* log_path) {
    auto* orders = new Order[N];

    OrderGenerator gen;
    gen.init(SEED, 0.20, 50.0, 10000);
    gen.generate(orders, N);

    auto* records = new PackedLatencyRecord[N];
    auto* spikes  = new SpikeEvent[10000];

    // Use a plausible TSC frequency (3.0 GHz for test portability)
    double tsc_ghz = 3.0;
    uint64_t thresh = (uint64_t)(500.0 * tsc_ghz);

    MatchingEngine<RecordingProbe> eng;
    eng.init(N, 0.20, tsc_ghz, thresh, records, spikes, 8500);
    eng.run(orders);

    // Drain fill ring to binary log
    BinaryLog blog;
    blog.open(log_path, N * sizeof(FillRecord) + 4096);
    FillRecord fr;
    while (eng.fill_ring_.pop(fr))
        blog.append(fr);
    std::string hash = blog.sha256();
    blog.close();
    eng.destroy();

    delete[] orders;
    delete[] records;
    delete[] spikes;
    return hash;
}

int main() {
    printf("=== replay_exact ===\n");

    printf("Run 1 (seed=%llu, n=%u)...\n", (unsigned long long)SEED, N);
    std::string hash1 = run_and_hash("/tmp/lf_test_run1.bin");
    printf("  SHA-256: %s\n", hash1.c_str());

    printf("Run 2 (seed=%llu, n=%u)...\n", (unsigned long long)SEED, N);
    std::string hash2 = run_and_hash("/tmp/lf_test_run2.bin");
    printf("  SHA-256: %s\n", hash2.c_str());

    remove("/tmp/lf_test_run1.bin");
    remove("/tmp/lf_test_run2.bin");

    if (hash1.empty() || hash2.empty()) {
        printf("FAIL: one or both hashes are empty (no fills generated?)\n");
        return 1;
    }

    if (hash1 == hash2) {
        printf("\nPASS: SHA-256 identical across runs — engine is deterministic.\n");
        printf("  fill_match = true\n");
        return 0;
    } else {
        printf("\nFAIL: SHA-256 mismatch — engine is NOT deterministic!\n");
        printf("  Run 1: %s\n", hash1.c_str());
        printf("  Run 2: %s\n", hash2.c_str());
        return 1;
    }
}
