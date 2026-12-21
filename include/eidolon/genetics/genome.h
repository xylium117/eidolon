#ifndef EIDOLON_GENETICS_GENOME_H
#define EIDOLON_GENETICS_GENOME_H

#include "eidolon/core/rng.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_gene_id {
    EID_GENE_MAX_SPEED = 0,
    EID_GENE_ACCELERATION,
    EID_GENE_BODY_SIZE,
    EID_GENE_METABOLIC_EFFICIENCY,
    EID_GENE_SENSORY_RADIUS,
    EID_GENE_FOOD_PREFERENCE, /* 0.0 = strict herbivore, 0.5 = omnivore, 1.0 = strict carnivore */
    EID_GENE_TEMP_TOLERANCE,  /* Thermal curve breadth (sigma in deg C) */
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
    /* Biological Realism v2 genes */
    EID_GENE_OPTIMAL_TEMP,   /* Preferred ambient temperature (deg C) */
    EID_GENE_ARMOR,          /* Shell/exoskeleton protection [0, 1] (adds mass) */
    EID_GENE_CAMOUFLAGE,     /* Visual stealth against predators [0, 1] */
    EID_GENE_IMMUNITY_LOCUS, /* MHC-like antigenic profile [0, 1] */
    EID_GENE_DETRITIVORY,    /* Ability to digest decaying carrion [0, 1] */
    EID_GENE_GROWTH_RATE,    /* Juvenile-to-adult growth investment [0.2, 1.0] */
    EID_GENE_SYMBIOSIS,      /* Mutualistic cleaner/pollinator trait [0, 1] */
    EID_GENE_PARASITISM,     /* Non-lethal energy-siphoning parasite trait [0, 1] */
    EID_GENE_AQUATIC,        /* <0.5 terrestrial, >=0.5 aquatic swimmer [0, 1] */
    EID_GENE_VENOM,          /* Toxic bite / deterrence [0, 1] */
    EID_GENE_PARENTAL_CARE,  /* Nursing & juvenile energy investment [0, 1] */
    EID_GENE_SEGMENTS,       /* Body segment count [1.0, 5.0] */
    EID_GENE_FIN_SIZE,       /* Swimming/steering appendage size [0.0, 1.0] */
    EID_GENE_FOV_ANGLE,      /* Sensory field-of-view half-angle [0.25, 1.0] */
    EID_GENE_ACTIVITY_PHASE, /* 0=nocturnal, 0.5=crepuscular, 1=diurnal [0, 1] */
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

/**
 * Diploid genome carrying two homologous allele sets.
 * Expressed phenotype is computed via codominant blending (0.5 * (a + b)).
 */
typedef struct eid_diploid_genome {
    eid_genome_t allele_a;
    eid_genome_t allele_b;
} eid_diploid_genome_t;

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

void eid_genome_crossover(const eid_genome_t* parent_a, const eid_genome_t* parent_b,
                          eid_genome_t* child, eid_crossover_mode_t mode, float weight_a,
                          eid_rng_t* rng);

uint32_t eid_genome_mutate(eid_genome_t* genome, const eid_mutation_params_t* params,
                           eid_rng_t* rng);

float eid_genome_distance(const eid_genome_t* a, const eid_genome_t* b);

/* Diploid genetics helpers */
void eid_diploid_from_haploid(eid_diploid_genome_t* dip, const eid_genome_t* g);
void eid_diploid_express(const eid_diploid_genome_t* dip, eid_genome_t* out_phenotype);
void eid_diploid_meiosis_gamete(const eid_diploid_genome_t* dip, eid_genome_t* out_gamete,
                                eid_rng_t* rng);
uint32_t eid_diploid_reproduce(const eid_diploid_genome_t* parent_a,
                               const eid_diploid_genome_t* parent_b,
                               eid_diploid_genome_t* out_child,
                               const eid_mutation_params_t* mut_params, bool mutate,
                               eid_rng_t* rng);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_GENETICS_GENOME_H */
