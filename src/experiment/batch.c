#include "eidolon/experiment/batch.h"

#include <ctype.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static bool json_find_number(const char* text, const char* key, double* out_val) {
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char* p = strstr(text, pattern);
    if (!p)
        return false;
    p += strlen(pattern);
    while (*p && (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n')) {
        ++p;
    }
    if (!*p || (!isdigit((unsigned char)*p) && *p != '-' && *p != '.')) {
        return false;
    }
    *out_val = strtod(p, NULL);
    return true;
}

static bool json_find_bool(const char* text, const char* key, bool* out_val) {
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    const char* p = strstr(text, pattern);
    if (!p)
        return false;
    p += strlen(pattern);
    while (*p && (*p == ' ' || *p == '\t' || *p == ':' || *p == '\r' || *p == '\n')) {
        ++p;
    }
    if (strncmp(p, "true", 4) == 0) {
        *out_val = true;
        return true;
    }
    if (strncmp(p, "false", 5) == 0) {
        *out_val = false;
        return true;
    }
    return false;
}

eid_status_t eid_config_load_json(const char* path, eid_sim_config_t* cfg, uint64_t* out_ticks) {
    if (!path || !cfg)
        return EID_ERR_INVALID_ARG;
    FILE* f = fopen(path, "rb");
    if (!f)
        return EID_ERR_IO;

    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (len <= 0 || len > 1024 * 1024) {
        fclose(f);
        return EID_ERR_IO;
    }

    char* buf = (char*)malloc((size_t)len + 1U);
    if (!buf) {
        fclose(f);
        return EID_ERR_OUT_OF_MEMORY;
    }
    size_t read_n = fread(buf, 1, (size_t)len, f);
    buf[read_n] = '\0';
    fclose(f);

    double v = 0.0;
    bool b = false;
    if (json_find_number(buf, "seed", &v))
        cfg->seed = (uint64_t)v;
    if (json_find_number(buf, "duration_ticks", &v) && out_ticks)
        *out_ticks = (uint64_t)v;
    if (json_find_number(buf, "tick_rate", &v) && v > 0.0)
        cfg->tick_rate_hz = v;
    if (json_find_number(buf, "width", &v) && v > 0.0)
        cfg->world.width = (float)v;
    if (json_find_number(buf, "height", &v) && v > 0.0)
        cfg->world.height = (float)v;
    if (json_find_number(buf, "resource_regeneration", &v) && v >= 0.0)
        cfg->world.regeneration_rate = (float)v;
    if (json_find_number(buf, "initial_count", &v) && v >= 0.0)
        cfg->initial_population = (uint32_t)v;
    if (json_find_number(buf, "maximum_count", &v) && v > 0.0)
        cfg->max_population = (uint32_t)v;
    if (json_find_number(buf, "initial_energy", &v) && v > 0.0)
        cfg->initial_energy = (float)v;
    if (json_find_bool(buf, "mutation_enabled", &b))
        cfg->mutation_enabled = b;
    if (json_find_bool(buf, "nutrient_recycling", &b))
        cfg->recycling_enabled = b;
    if (json_find_bool(buf, "predation_enabled", &b))
        cfg->predation_enabled = b;
    if (json_find_bool(buf, "chemical_signalling", &b))
        cfg->pheromones_enabled = b;

    if (strstr(buf, "\"reflective\"") != NULL) {
        cfg->world.boundary_mode = EID_BOUNDARY_REFLECTIVE;
    } else if (strstr(buf, "\"bounded\"") != NULL) {
        cfg->world.boundary_mode = EID_BOUNDARY_BOUNDED;
    }

    free(buf);
    return eid_sim_config_validate(cfg);
}

eid_status_t eid_experiment_run_sweep(const eid_sim_config_t* base_cfg, uint64_t start_seed,
                                      uint32_t seed_count, uint64_t ticks_per_run,
                                      const char* out_csv_path) {
    if (!base_cfg || seed_count == 0U)
        return EID_ERR_INVALID_ARG;

    FILE* csv = NULL;
    if (out_csv_path) {
        csv = fopen(out_csv_path, "w");
        if (!csv)
            return EID_ERR_IO;
        fprintf(csv, "seed,ticks,final_pop,herbivores,predators,active_species,total_species,"
                     "total_births,total_deaths,deaths_predation,mean_generation,"
                     "genetic_variance,species_entropy,state_hash\n");
    }

    printf("Eidolon Batch Sweep: seeds=%u (start=%" PRIu64 "), ticks=%" PRIu64 "\n", seed_count,
           start_seed, ticks_per_run);

    for (uint32_t s = 0; s < seed_count; ++s) {
        eid_sim_config_t cfg = *base_cfg;
        cfg.seed = start_seed + (uint64_t)s;

        eid_simulation_t sim;
        eid_status_t st = eid_simulation_init(&sim, &cfg);
        if (st != EID_OK) {
            if (csv)
                fclose(csv);
            return st;
        }
        for (uint64_t t = 0; t < ticks_per_run; ++t) {
            eid_simulation_step(&sim);
        }

        const eid_sim_stats_t* r = &sim.stats;
        printf("  seed=%5" PRIu64
               " | pop=%5u (H:%4u P:%4u) | species=%3u/%3u | H=%.3f | gen=%4.2f | hash=%016" PRIx64
               "\n",
               cfg.seed, r->population, r->herbivore_count, r->predator_count, r->active_species,
               r->total_species, r->species_entropy, r->mean_generation, r->state_hash);
        if (csv) {
            fprintf(csv,
                    "%" PRIu64 ",%" PRIu64 ",%u,%u,%u,%u,%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64
                    ",%.4f,%.6f,%.4f,%016" PRIx64 "\n",
                    cfg.seed, r->tick, r->population, r->herbivore_count, r->predator_count,
                    r->active_species, r->total_species, r->total_births, r->total_deaths,
                    r->deaths_predation, r->mean_generation, r->genetic_variance,
                    r->species_entropy, r->state_hash);
        }
        eid_simulation_destroy(&sim);
    }

    if (csv)
        fclose(csv);
    return EID_OK;
}

static int cmp_double(const void* a, const void* b) {
    double da = *(const double*)a;
    double db = *(const double*)b;
    return (da > db) - (da < db);
}

static double now_ms(void) { return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC; }

static void bench_one(uint32_t init_pop, uint32_t max_pop, uint32_t ticks, uint32_t threads) {
    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.seed = 100ULL + init_pop;
    cfg.initial_population = init_pop;
    cfg.max_population = max_pop;
    cfg.worker_threads = threads;
    cfg.world.initial_density = 0.85f;
    cfg.world.regeneration_rate = 0.15f;

    eid_simulation_t sim;
    if (eid_simulation_init(&sim, &cfg) != EID_OK)
        return;

    double* tick_ms = (double*)malloc(ticks * sizeof(double));
    if (!tick_ms) {
        eid_simulation_destroy(&sim);
        return;
    }

    double t_start = now_ms();
    for (uint32_t t = 0; t < ticks; ++t) {
        double t0 = now_ms();
        eid_simulation_step(&sim);
        tick_ms[t] = now_ms() - t0;
    }
    double total_ms = now_ms() - t_start;
    qsort(tick_ms, ticks, sizeof(double), cmp_double);

    printf("  threads=%u init=%5u final=%5u ticks=%3u | total=%7.1fms | avg=%6.3fms p95=%6.3fms | "
           "%7.1f ticks/s\n",
           threads, init_pop, sim.stats.population, ticks, total_ms, total_ms / (double)ticks,
           tick_ms[(size_t)(ticks * 0.95)],
           (total_ms > 0.0) ? ((double)ticks * 1000.0 / total_ms) : 0.0);

    free(tick_ms);
    eid_simulation_destroy(&sim);
}

void eid_experiment_run_benchmark(uint32_t worker_threads) {
    printf("Eidolon Built-in Benchmark (Full Ecology + Spatial Grid + Speciation + Utility AI)\n");
    bench_one(200U, 2048U, 150U, worker_threads);
    bench_one(1000U, 4096U, 150U, worker_threads);
    bench_one(4000U, 8192U, 80U, worker_threads);
}
