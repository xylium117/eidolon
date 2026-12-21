#ifndef EIDOLON_ANALYTICS_ANALYTICS_H
#define EIDOLON_ANALYTICS_ANALYTICS_H

#include "eidolon/genetics/speciation.h"
#include "eidolon/organism/organism.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_emergence_flag {
    EID_EMERGE_NONE = 0,
    EID_EMERGE_POP_COLLAPSE = 1 << 0,
    EID_EMERGE_BOTTLENECK = 1 << 1,
    EID_EMERGE_SPECIATION_BURST = 1 << 2,
    EID_EMERGE_MASS_EXTINCTION = 1 << 3
} eid_emergence_flag_t;

typedef struct eid_analytics_report {
    uint32_t active_species;
    uint32_t total_species;
    float species_shannon_entropy;
    float trait_mean[EID_GENE_COUNT];
    float trait_variance[EID_GENE_COUNT];
    float corr_speed_offspring;
    float corr_size_offspring;
    float corr_eff_offspring;
    uint32_t emergence_flags;
} eid_analytics_report_t;

/**
 * Computes Shannon entropy H = -sum(p_i * ln(p_i)) over active species counts.
 */
float eid_analytics_shannon_entropy(const eid_species_registry_t* reg);

/**
 * Computes Pearson correlation between two equal-length float arrays.
 * Returns 0.0f if variance is negligible or count < 2.
 */
float eid_analytics_pearson_r(const float* x, const float* y, uint32_t count);

/**
 * Populates a full evolutionary analytics report from current organism & species state.
 */
void eid_analytics_compute(eid_analytics_report_t* report, const eid_organism_store_t* store,
                           const eid_species_registry_t* reg, uint32_t prev_population,
                           uint32_t prev_active_species);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_ANALYTICS_ANALYTICS_H */
