#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "eidolon/core/simulation.h"
#include "eidolon/spatial/spatial_grid.h"

static int cmp_double(const void* a, const void* b) {
    double da = *(const double*)a;
    double db = *(const double*)b;
    return (da > db) - (da < db);
}

static double now_ms(void) {
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static void run_bench(uint32_t init_pop, uint32_t max_pop, uint32_t ticks) {
    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.seed = 100ULL + init_pop;
    cfg.initial_population = init_pop;
    cfg.max_population = max_pop;
    cfg.world.initial_density = 0.85f;
    cfg.world.regeneration_rate = 0.15f;

    eid_simulation_t sim;
    if (eid_simulation_init(&sim, &cfg) != EID_OK) {
        fprintf(stderr, "Failed to init benchmark for pop=%u\n", init_pop);
        return;
    }

    double* tick_ms = (double*)malloc(ticks * sizeof(double));
    if (!tick_ms) {
        eid_simulation_destroy(&sim);
        return;
    }

    double total_start = now_ms();
    for (uint32_t t = 0; t < ticks; ++t) {
        double t0 = now_ms();
        eid_simulation_step(&sim);
        tick_ms[t] = now_ms() - t0;
    }
    double total_ms = now_ms() - total_start;

    qsort(tick_ms, ticks, sizeof(double), cmp_double);
    double avg_ms = total_ms / (double)ticks;
    double p95_ms = tick_ms[(size_t)(ticks * 0.95)];
    double p99_ms = tick_ms[(size_t)(ticks * 0.99)];
    double tps = (total_ms > 0.0) ? ((double)ticks * 1000.0 / total_ms) : 0.0;

    printf(
        "  init_pop=%5u final_pop=%5u ticks=%4u | total=%7.1fms | avg=%6.3fms p95=%6.3fms p99=%6.3fms | %8.1f ticks/s\n",
        init_pop, sim.stats.population, ticks, total_ms, avg_ms, p95_ms, p99_ms, tps
    );

    free(tick_ms);
    eid_simulation_destroy(&sim);
}

int main(void) {
    printf("Eidolon Phase 1-5 Benchmark (CPU single-threaded, SoA, Release)\n");
    run_bench(100U, 2048U, 200U);
    run_bench(1000U, 4096U, 200U);
    run_bench(4000U, 8192U, 100U);
    return 0;
}
