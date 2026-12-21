#ifndef EIDOLON_GENETICS_GENOME_H
#define EIDOLON_GENETICS_GENOME_H

#include <stdint.h>
#include "eidolon/core/rng.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_gene_id {
    EID_GENE_MAX_SPEED = 0,
    EID_GENE_ACCELERATION,
    EID_GENE_BODY_SIZE,
    EID_GENE_METABOLIC_EFFICIENCY,
    EID_GENE_SENSORY_RADIUS,
    EID_GENE_FOOD_PREFERENCE,       /* 0.0 = herbivore, 1.0 = carnivore */
    EID_GENE_TEMP_TOLERANCE,
    EID_GENE_TOXICITY_RESISTANCE,
    EID_GENE_REPRO_THRESHOLD,
    EID_GENE_MUTATION_PROB,
    EID_GENE_MUTATION_STRENGTH,
    EID_GENE_LIFESPAN,
    EID_GENE_AGGRESSION,
    EID_GENE_FEAR_RESPONSE,
    EID_GENE_EXPLORATION,
    EID_GENE_SOCIAL_ATTRACTION,
    EID_GENE_CHEM_SIGNALLING,
    EID_GENE_RESOURCE_STORAGE,
    EID_GENE_COUNT
} eid_gene_id_t;

typedef enum eid_crossover_mode {
    EID_CROSSOVER_SINGLE_POINT = 0,
    EID_CROSSOVER_UNIFORM = 1,
    EID_CROSSOVER_WEIGHTED = 2
} eid_crossover_mode_t;

typedef struct eid_gene_spec {
    const char* name;
    float min_val;
    float max_val;
    float default_val;
    float weight;
} eid_gene_spec_t;

typedef struct eid_genome {
    float genes[EID_GENE_COUNT];
} eid_genome_t;

typedef struct eid_mutation_params {
    float global_prob_scale;
    float global_strength_scale;
    float rare_large_prob;
    float rare_large_scale;
} eid_mutation_params_t;

const eid_gene_spec_t* eid_gene_spec_get(eid_gene_id_t id);
eid_mutation_params_t eid_mutation_params_default(void);

void eid_genome_init_default(eid_genome_t* genome);
void eid_genome_init_random(eid_genome_t* genome, eid_rng_t* rng);
void eid_genome_clamp(eid_genome_t* genome);
float eid_genome_normalize_gene(eid_gene_id_t id, float value);

/**
 * Combines two parent genomes into a child genome using the specified mode.
 */
void eid_genome_crossover(
    const eid_genome_t* parent_a,
    const eid_genome_t* parent_b,
    eid_genome_t* child,
    eid_crossover_mode_t mode,
    float weight_a,
    eid_rng_t* rng
);

/**
 * Applies deterministic Gaussian mutation with optional rare large-scale events.
 * Returns the number of genes mutated.
 */
uint32_t eid_genome_mutate(
    eid_genome_t* genome,
    const eid_mutation_params_t* params,
    eid_rng_t* rng
);

/**
 * Normalized weighted Euclidean genetic distance in [0, 1].
 */
float eid_genome_distance(const eid_genome_t* a, const eid_genome_t* b);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_GENETICS_GENOME_H */
