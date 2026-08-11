



#include "../../engine/matching_engine.h"
#include "../../engine/order_generator.h"
#include "../../infra/binary_log.h"
#include <cstdio>
#include <cstring>

static const uint32_t N = 200000;
static const uint64_t SEED = 42;


static std::string run_and_hash(const char* log_path, const char* policy) {
    auto* orders = new Order[N];

    OrderGenerator gen;
    gen.init(SEED, 0.20, 50.0, 10000);
    gen.generate(orders, N);

    auto* records = new PackedLatencyRecord[N];
    auto* spikes  = new SpikeEvent[10000];


    double tsc_ghz = 3.0;
    uint64_t thresh = (uint64_t)(500.0 * tsc_ghz);

    MatchingEngine<RecordingProbe> eng;
    eng.init(N, 0.20, tsc_ghz, thresh, records, spikes, 8500, policy);
    eng.run(orders);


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

    const char* policies[] = {"canonical", "toxic_defense"};

    for (int p_idx = 0; p_idx < 2; p_idx++) {
        const char* p = policies[p_idx];
        printf("\n--- Policy: %s ---\n", p);

        std::string h1 = run_and_hash("/tmp/lf_test_run1.bin", p);
        printf("  Run 1 SHA: %s\n", h1.c_str());

        std::string h2 = run_and_hash("/tmp/lf_test_run2.bin", p);
        printf("  Run 2 SHA: %s\n", h2.c_str());

        if (h1.empty() || h2.empty() || h1 != h2) {
            printf("\nFAIL: SHA-256 mismatch or empty (%s)!\n", p);
            return 1;
        }
        printf("PASS: Deterministic for policy %s.\n", p);
    }
    remove("/tmp/lf_test_run1.bin");
    remove("/tmp/lf_test_run2.bin");

    printf("\nALL DETERMINISM CHECKS PASSED.\n");
    return 0;
}
