#include "eidolon/organism/organism.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/core/hash.h"

#define EID_ALLOC_ARRAY(store_ptr, field, type, cap)            \
    do {                                                        \
        (store_ptr)->field = (type*)calloc((cap), sizeof(type));\
        if (!(store_ptr)->field) {                              \
            eid_organism_store_destroy(store_ptr);              \
            return EID_ERR_OUT_OF_MEMORY;                       \
        }                                                       \
    } while (0)

eid_status_t eid_organism_store_init(eid_organism_store_t* store, uint32_t capacity) {
    if (!store || capacity == 0U || capacity == EIDOLON_INVALID_INDEX) {
        return EID_ERR_INVALID_ARG;
    }
    memset(store, 0, sizeof(*store));

    eid_status_t st = eid_entity_pool_init(&store->pool, capacity);
    if (st != EID_OK) {
        return st;
    }
    store->capacity = capacity;
    store->next_id = 1ULL;

    EID_ALLOC_ARRAY(store, id, uint64_t, capacity);
    EID_ALLOC_ARRAY(store, parent_id, uint64_t, capacity);
    EID_ALLOC_ARRAY(store, species_id, uint32_t, capacity);
    EID_ALLOC_ARRAY(store, generation, uint32_t, capacity);
    EID_ALLOC_ARRAY(store, birth_tick, uint64_t, capacity);

    EID_ALLOC_ARRAY(store, pos_x, float, capacity);
    EID_ALLOC_ARRAY(store, pos_y, float, capacity);
    EID_ALLOC_ARRAY(store, vel_x, float, capacity);
    EID_ALLOC_ARRAY(store, vel_y, float, capacity);
    EID_ALLOC_ARRAY(store, orientation, float, capacity);

    EID_ALLOC_ARRAY(store, age, float, capacity);
    EID_ALLOC_ARRAY(store, energy, float, capacity);
    EID_ALLOC_ARRAY(store, health, float, capacity);
    EID_ALLOC_ARRAY(store, body_size, float, capacity);
    EID_ALLOC_ARRAY(store, mass, float, capacity);
    EID_ALLOC_ARRAY(store, max_energy, float, capacity);
    EID_ALLOC_ARRAY(store, metabolic_rate, float, capacity);
    EID_ALLOC_ARRAY(store, sensory_radius, float, capacity);
    EID_ALLOC_ARRAY(store, lifetime_food, float, capacity);
    EID_ALLOC_ARRAY(store, offspring_count, uint32_t, capacity);
    EID_ALLOC_ARRAY(store, behaviour, uint8_t, capacity);

    EID_ALLOC_ARRAY(store, sensed_food, float, capacity);
    EID_ALLOC_ARRAY(store, sensed_grad_x, float, capacity);
    EID_ALLOC_ARRAY(store, sensed_grad_y, float, capacity);

    EID_ALLOC_ARRAY(store, genomes, eid_genome_t, capacity);

    return EID_OK;
}

void eid_organism_store_destroy(eid_organism_store_t* store) {
    if (!store) {
        return;
    }
    eid_entity_pool_destroy(&store->pool);
    free(store->id);
    free(store->parent_id);
    free(store->species_id);
    free(store->generation);
    free(store->birth_tick);

    free(store->pos_x);
    free(store->pos_y);
    free(store->vel_x);
    free(store->vel_y);
    free(store->orientation);

    free(store->age);
    free(store->energy);
    free(store->health);
    free(store->body_size);
    free(store->mass);
    free(store->max_energy);
    free(store->metabolic_rate);
    free(store->sensory_radius);
    free(store->lifetime_food);
    free(store->offspring_count);
    free(store->behaviour);

    free(store->sensed_food);
    free(store->sensed_grad_x);
    free(store->sensed_grad_y);

    free(store->genomes);
    memset(store, 0, sizeof(*store));
}

void eid_organism_store_reset(eid_organism_store_t* store) {
    if (!store) {
        return;
    }
    eid_entity_pool_reset(&store->pool);
    store->high_water = 0U;
    store->next_id = 1ULL;
}

eid_handle_t eid_organism_spawn(eid_organism_store_t* store, const eid_spawn_params_t* params) {
    if (!store || !params || !params->genome) {
        return eid_handle_invalid();
    }
    eid_handle_t h = eid_entity_pool_alloc(&store->pool);
    if (h.index == EIDOLON_INVALID_INDEX) {
        return h;
    }

    uint32_t i = h.index;
    if (i + 1U > store->high_water) {
        store->high_water = i + 1U;
    }

    store->id[i] = store->next_id++;
    store->parent_id[i] = params->parent_id;
    store->species_id[i] = params->species_id;
    store->generation[i] = params->generation;
    store->birth_tick[i] = params->birth_tick;

    store->pos_x[i] = params->position.x;
    store->pos_y[i] = params->position.y;
    store->vel_x[i] = params->velocity.x;
    store->vel_y[i] = params->velocity.y;
    store->orientation[i] = atan2f(params->velocity.y, params->velocity.x);

    store->genomes[i] = *params->genome;
    eid_genome_clamp(&store->genomes[i]);

    float size = store->genomes[i].genes[EID_GENE_BODY_SIZE];
    float eff = store->genomes[i].genes[EID_GENE_METABOLIC_EFFICIENCY];
    float mass = size * size; /* 2D area-proportional mass */

    store->age[i] = 0.0f;
    store->health[i] = 1.0f;
    store->body_size[i] = size;
    store->mass[i] = mass;
    store->max_energy[i] = 140.0f + 120.0f * mass;
    store->energy[i] = params->initial_energy;
    if (store->energy[i] > store->max_energy[i]) {
        store->energy[i] = store->max_energy[i];
    }
    /* Larger organisms have higher basal cost; higher efficiency reduces it. */
    store->metabolic_rate[i] = (0.45f * powf(mass, 0.75f)) / eff;
    store->sensory_radius[i] = store->genomes[i].genes[EID_GENE_SENSORY_RADIUS];
    store->lifetime_food[i] = 0.0f;
    store->offspring_count[i] = 0U;
    store->behaviour[i] = (uint8_t)EID_BEHAV_WANDER;
    store->sensed_food[i] = 0.0f;
    store->sensed_grad_x[i] = 0.0f;
    store->sensed_grad_y[i] = 0.0f;

    return h;
}

bool eid_organism_kill(eid_organism_store_t* store, eid_handle_t handle) {
    if (!store) {
        return false;
    }
    return eid_entity_pool_free(&store->pool, handle);
}

bool eid_organism_is_alive_index(const eid_organism_store_t* store, uint32_t index) {
    if (!store || index >= store->capacity) {
        return false;
    }
    return store->pool.alive[index] != 0U;
}

uint64_t eid_organism_store_hash(const eid_organism_store_t* store, uint64_t hash) {
    hash = eid_hash_u32(hash, store->pool.alive_count);
    for (uint32_t i = 0; i < store->high_water; ++i) {
        if (!store->pool.alive[i]) {
            continue;
        }
        hash = eid_hash_u64(hash, store->id[i]);
        hash = eid_hash_u32(hash, store->generation[i]);
        hash = eid_hash_f32(hash, store->pos_x[i]);
        hash = eid_hash_f32(hash, store->pos_y[i]);
        hash = eid_hash_f32(hash, store->vel_x[i]);
        hash = eid_hash_f32(hash, store->vel_y[i]);
        hash = eid_hash_f32(hash, store->energy[i]);
        hash = eid_hash_f32(hash, store->age[i]);
        hash = eid_hash_u32(hash, store->offspring_count[i]);
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            hash = eid_hash_f32(hash, store->genomes[i].genes[g]);
        }
    }
    return hash;
}
