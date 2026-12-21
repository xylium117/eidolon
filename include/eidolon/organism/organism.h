#ifndef EIDOLON_ORGANISM_ORGANISM_H
#define EIDOLON_ORGANISM_ORGANISM_H

#include <stdint.h>
#include "eidolon/core/entity.h"
#include "eidolon/core/types.h"
#include "eidolon/genetics/genome.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Structure-of-Arrays (SoA) storage for autonomous organisms.
 * Eliminates per-organism heap allocations and improves cache locality
 * during phased simulation updates.
 */
typedef struct eid_organism_store {
    uint32_t capacity;
    uint32_t high_water; /* Exclusive upper bound of ever-activated indices */
    uint64_t next_id;
    eid_entity_pool_t pool;

    /* Identity & ancestry */
    uint64_t* id;
    uint64_t* parent_id;
    uint32_t* species_id;
    uint32_t* generation;
    uint64_t* birth_tick;

    /* Kinematics */
    float* pos_x;
    float* pos_y;
    float* vel_x;
    float* vel_y;
    float* orientation;

    /* Physiology & metabolism */
    float* age;
    float* energy;
    float* health;
    float* body_size;
    float* mass;
    float* max_energy;
    float* metabolic_rate;
    float* sensory_radius;
    float* lifetime_food;
    uint32_t* offspring_count;
    uint8_t* behaviour;

    /* Sensing cache */
    float* sensed_food;
    float* sensed_grad_x;
    float* sensed_grad_y;

    /* Genetics */
    eid_genome_t* genomes;
} eid_organism_store_t;

typedef struct eid_spawn_params {
    uint64_t parent_id;
    uint32_t species_id;
    uint32_t generation;
    uint64_t birth_tick;
    eid_vec2_t position;
    eid_vec2_t velocity;
    float initial_energy;
    const eid_genome_t* genome;
} eid_spawn_params_t;

eid_status_t eid_organism_store_init(eid_organism_store_t* store, uint32_t capacity);
void eid_organism_store_destroy(eid_organism_store_t* store);
void eid_organism_store_reset(eid_organism_store_t* store);

eid_handle_t eid_organism_spawn(eid_organism_store_t* store, const eid_spawn_params_t* params);
bool eid_organism_kill(eid_organism_store_t* store, eid_handle_t handle);
bool eid_organism_is_alive_index(const eid_organism_store_t* store, uint32_t index);

uint64_t eid_organism_store_hash(const eid_organism_store_t* store, uint64_t hash);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_ORGANISM_ORGANISM_H */
