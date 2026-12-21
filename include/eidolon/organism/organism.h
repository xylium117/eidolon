#ifndef EIDOLON_ORGANISM_ORGANISM_H
#define EIDOLON_ORGANISM_ORGANISM_H

#include <stdint.h>
#include "eidolon/behaviour/neural_network.h"
#include "eidolon/core/entity.h"
#include "eidolon/core/types.h"
#include "eidolon/genetics/genome.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_life_stage {
    EID_STAGE_EMBRYO = 0,
    EID_STAGE_JUVENILE = 1,
    EID_STAGE_ADULT = 2,
    EID_STAGE_ELDER = 3
} eid_life_stage_t;

const char* eid_life_stage_str(uint8_t stage);

/**
 * Structure-of-Arrays (SoA) storage for autonomous organisms.
 * Includes diploid genetics, ontogeny (juvenile->adult), digestion gut,
 * Red Queen pathogen/immunity state, and recurrent neural network brains.
 */
typedef struct eid_organism_store {
    uint32_t capacity;
    uint32_t high_water;
    uint64_t next_id;
    eid_entity_pool_t pool;

    /* Identity & ancestry */
    uint64_t* id;
    uint64_t* parent_id;
    uint64_t* parent_b_id; /* Second parent for sexual reproduction (0 if asexual) */
    uint32_t* species_id;
    uint32_t* generation;
    uint64_t* birth_tick;

    /* Kinematics */
    float* pos_x;
    float* pos_y;
    float* vel_x;
    float* vel_y;
    float* orientation;

    /* Physiology, ontogeny & digestion */
    float* age;
    float* energy;
    float* gut_food;        /* Undigested biomass queue */
    float* health;
    float* body_size;       /* Current size (grows from juvenile to adult) */
    float* growth_stage;    /* [0.35, 1.0]; mature when >= 0.80 */
    float* mass;            /* Includes armor mass penalty */
    float* max_energy;
    float* metabolic_rate;
    float* sensory_radius;
    float* repro_cooldown;
    float* hunt_cooldown;
    float* lifetime_food;
    uint32_t* offspring_count;
    uint8_t* behaviour;
    uint8_t* life_stage;
    uint8_t* sleep_state;    /* 0=awake, 1=circadian sleep, 2=cold torpor */

    /* Red Queen pathogen & immunity state */
    uint8_t* infected;
    float* pathogen_antigen; /* [0, 1] strain signature */
    float* infection_timer;
    float* immune_memory;    /* Learned resistance to last cleared strain */

    /* Phenotypic plasticity & epigenetic acclimatization */
    float* acclimated_temp;  /* Shifts gradually toward ambient temperature */
    float* induced_armor;    /* Inducible defensive spines when alarm signals are high */

    /* Sensing cache */
    float* sensed_food;
    float* sensed_grad_x;
    float* sensed_grad_y;

    /* Spatial memory & cultural social learning */
    float* mem_food_x;
    float* mem_food_y;
    float* mem_food_val;
    float* mem_danger_x;
    float* mem_danger_y;
    float* mem_danger_val;

    /* Genetics & evolved recurrent brains */
    eid_genome_t* genomes;             /* Expressed phenotype */
    eid_diploid_genome_t* diploids;    /* Homologous allele pairs */
    eid_neural_net_t* brains;          /* Evolved recurrent neural controller */
    float (*nn_hidden)[EID_NN_HIDDEN]; /* Per-organism recurrent hidden state */
} eid_organism_store_t;

typedef struct eid_spawn_params {
    uint64_t parent_id;
    uint64_t parent_b_id;
    uint32_t species_id;
    uint32_t generation;
    uint64_t birth_tick;
    eid_vec2_t position;
    eid_vec2_t velocity;
    float initial_energy;
    float initial_growth; /* 0.0 => default (1.0 for gen 0, 0.45 for offspring) */
    const eid_genome_t* genome;
    const eid_diploid_genome_t* diploid; /* Optional; if NULL, copied from genome */
    const eid_neural_net_t* brain;       /* Optional; if NULL, zeroed/uninitialized */
} eid_spawn_params_t;

eid_status_t eid_organism_store_init(eid_organism_store_t* store, uint32_t capacity);
void eid_organism_store_destroy(eid_organism_store_t* store);
void eid_organism_store_reset(eid_organism_store_t* store);

eid_handle_t eid_organism_spawn(eid_organism_store_t* store, const eid_spawn_params_t* params);
bool eid_organism_kill(eid_organism_store_t* store, eid_handle_t handle);
bool eid_organism_is_alive_index(const eid_organism_store_t* store, uint32_t index);

/**
 * Recomputes size, mass, max_energy, and basal metabolic rate from growth_stage & genome.
 */
void eid_organism_refresh_physiology(eid_organism_store_t* store, uint32_t index);

uint64_t eid_organism_store_hash(const eid_organism_store_t* store, uint64_t hash);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_ORGANISM_ORGANISM_H */
