#ifndef EIDOLON_EXPERIMENT_BATCH_H
#define EIDOLON_EXPERIMENT_BATCH_H

#include "eidolon/core/simulation.h"
#include "eidolon/core/types.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Loads simulation parameters from a JSON experiment file (e.g. experiments/default.json).
 * Unspecified fields retain their defaults in `cfg`.
 */
eid_status_t eid_config_load_json(const char* path, eid_sim_config_t* cfg, uint64_t* out_ticks);

/**
 * Runs a multi-seed batch sweep and writes aggregate results to CSV.
 */
eid_status_t eid_experiment_run_sweep(const eid_sim_config_t* base_cfg, uint64_t start_seed,
                                      uint32_t seed_count, uint64_t ticks_per_run,
                                      const char* out_csv_path);

/**
 * Runs the built-in performance benchmark across multiple population scales and thread counts.
 */
void eid_experiment_run_benchmark(uint32_t worker_threads);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_EXPERIMENT_BATCH_H */
