#include "eidolon/organism/organism.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/core/hash.h"

#define EID_ALLOC_ARRAY(store_ptr, field, type, cap)                                               \
    do {                                                                                           \
        (store_ptr)->field = (type*)calloc((cap), sizeof(type));                                   \
        if (!(store_ptr)->field) {                                                                 \
            eid_organism_store_destroy(store_ptr);                                                 \
            return EID_ERR_OUT_OF_MEMORY;                                                          \
        }                                                                                          \
    } while (0)

const char* eid_life_stage_str(uint8_t stage) {
    switch (stage) {
    case EID_STAGE_EMBRYO:
        return "Embryo";
    case EID_STAGE_JUVENILE:
        return "Juvenile";
    case EID_STAGE_ADULT:
        return "Adult";
    case EID_STAGE_ELDER:
        return "Elder";
    default:
        return "Unknown";
    }
}

eid_status_t eid_organism_store_init(eid_organism_store_t* store, uint32_t capacity) {
    if (!store || capacity == 0U || capacity == EIDOLON_INVALID_INDEX) {
        return EID_ERR_INVALID_ARG;
    }
    memset(store, 0, sizeof(*store));

    eid_status_t st = eid_entity_pool_init(&store->pool, capacity);
    if (st != EID_OK)
        return st;
    store->capacity = capacity;
    store->next_id = 1ULL;

    EID_ALLOC_ARRAY(store, id, uint64_t, capacity);
    EID_ALLOC_ARRAY(store, parent_id, uint64_t, capacity);
    EID_ALLOC_ARRAY(store, parent_b_id, uint64_t, capacity);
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
    EID_ALLOC_ARRAY(store, gut_food, float, capacity);
    EID_ALLOC_ARRAY(store, health, float, capacity);
    EID_ALLOC_ARRAY(store, body_size, float, capacity);
    EID_ALLOC_ARRAY(store, growth_stage, float, capacity);
    EID_ALLOC_ARRAY(store, mass, float, capacity);
    EID_ALLOC_ARRAY(store, max_energy, float, capacity);
    EID_ALLOC_ARRAY(store, metabolic_rate, float, capacity);
    EID_ALLOC_ARRAY(store, sensory_radius, float, capacity);
    EID_ALLOC_ARRAY(store, repro_cooldown, float, capacity);
    EID_ALLOC_ARRAY(store, hunt_cooldown, float, capacity);
    EID_ALLOC_ARRAY(store, lifetime_food, float, capacity);
    EID_ALLOC_ARRAY(store, offspring_count, uint32_t, capacity);
    EID_ALLOC_ARRAY(store, behaviour, uint8_t, capacity);
    EID_ALLOC_ARRAY(store, life_stage, uint8_t, capacity);
    EID_ALLOC_ARRAY(store, sleep_state, uint8_t, capacity);

    EID_ALLOC_ARRAY(store, infected, uint8_t, capacity);
    EID_ALLOC_ARRAY(store, pathogen_antigen, float, capacity);
    EID_ALLOC_ARRAY(store, infection_timer, float, capacity);
    EID_ALLOC_ARRAY(store, immune_memory, float, capacity);

    EID_ALLOC_ARRAY(store, acclimated_temp, float, capacity);
    EID_ALLOC_ARRAY(store, induced_armor, float, capacity);

    EID_ALLOC_ARRAY(store, sensed_food, float, capacity);
    EID_ALLOC_ARRAY(store, sensed_grad_x, float, capacity);
    EID_ALLOC_ARRAY(store, sensed_grad_y, float, capacity);

    EID_ALLOC_ARRAY(store, mem_food_x, float, capacity);
    EID_ALLOC_ARRAY(store, mem_food_y, float, capacity);
    EID_ALLOC_ARRAY(store, mem_food_val, float, capacity);
    EID_ALLOC_ARRAY(store, mem_danger_x, float, capacity);
    EID_ALLOC_ARRAY(store, mem_danger_y, float, capacity);
    EID_ALLOC_ARRAY(store, mem_danger_val, float, capacity);

    EID_ALLOC_ARRAY(store, genomes, eid_genome_t, capacity);
    EID_ALLOC_ARRAY(store, diploids, eid_diploid_genome_t, capacity);
    EID_ALLOC_ARRAY(store, brains, eid_neural_net_t, capacity);
    store->nn_hidden = (float (*)[EID_NN_HIDDEN])calloc(capacity, sizeof(*store->nn_hidden));
    if (!store->nn_hidden) {
        eid_organism_store_destroy(store);
        return EID_ERR_OUT_OF_MEMORY;
    }

    return EID_OK;
}

void eid_organism_store_destroy(eid_organism_store_t* store) {
    if (!store)
        return;
    eid_entity_pool_destroy(&store->pool);
    free(store->id);
    free(store->parent_id);
    free(store->parent_b_id);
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
    free(store->gut_food);
    free(store->health);
    free(store->body_size);
    free(store->growth_stage);
    free(store->mass);
    free(store->max_energy);
    free(store->metabolic_rate);
    free(store->sensory_radius);
    free(store->repro_cooldown);
    free(store->hunt_cooldown);
    free(store->lifetime_food);
    free(store->offspring_count);
    free(store->behaviour);
    free(store->life_stage);
    free(store->sleep_state);

    free(store->infected);
    free(store->pathogen_antigen);
    free(store->infection_timer);
    free(store->immune_memory);

    free(store->acclimated_temp);
    free(store->induced_armor);

    free(store->sensed_food);
    free(store->sensed_grad_x);
    free(store->sensed_grad_y);

    free(store->mem_food_x);
    free(store->mem_food_y);
    free(store->mem_food_val);
    free(store->mem_danger_x);
    free(store->mem_danger_y);
    free(store->mem_danger_val);

    free(store->genomes);
    free(store->diploids);
    free(store->brains);
    free(store->nn_hidden);
    memset(store, 0, sizeof(*store));
}

void eid_organism_store_reset(eid_organism_store_t* store) {
    if (!store)
        return;
    eid_entity_pool_reset(&store->pool);
    store->high_water = 0U;
    store->next_id = 1ULL;
}

void eid_organism_refresh_physiology(eid_organism_store_t* store, uint32_t i) {
    const eid_genome_t* g = &store->genomes[i];
    float stage = store->growth_stage[i];
    if (stage < 0.35f)
        stage = 0.35f;
    if (stage > 1.0f)
        stage = 1.0f;

    float adult_size = g->genes[EID_GENE_BODY_SIZE];
    float size = adult_size * stage;
    float armor = g->genes[EID_GENE_ARMOR];
    float eff = g->genes[EID_GENE_METABOLIC_EFFICIENCY];
    float storage = g->genes[EID_GENE_RESOURCE_STORAGE];

    /* Armor increases structural mass by up to +45%, trading speed for defense. */
    float mass = size * size * (1.0f + 0.45f * armor);

    store->body_size[i] = size;
    store->mass[i] = mass;
    store->max_energy[i] = (125.0f + 125.0f * mass) * storage;
    /* Basal metabolism scales with Kleiber's 3/4 power law, plus armor/immune upkeep. */
    store->metabolic_rate[i] = (0.34f * powf(mass, 0.75f) + 0.09f * armor) / eff;
    store->sensory_radius[i] = g->genes[EID_GENE_SENSORY_RADIUS] * (0.65f + 0.35f * stage);
}

eid_handle_t eid_organism_spawn(eid_organism_store_t* store, const eid_spawn_params_t* params) {
    if (!store || !params || (!params->genome && !params->diploid)) {
        return eid_handle_invalid();
    }
    eid_handle_t h = eid_entity_pool_alloc(&store->pool);
    if (h.index == EIDOLON_INVALID_INDEX)
        return h;

    uint32_t i = h.index;
    if (i + 1U > store->high_water) {
        store->high_water = i + 1U;
    }

    store->id[i] = store->next_id++;
    store->parent_id[i] = params->parent_id;
    store->parent_b_id[i] = params->parent_b_id;
    store->species_id[i] = params->species_id;
    store->generation[i] = params->generation;
    store->birth_tick[i] = params->birth_tick;

    store->pos_x[i] = params->position.x;
    store->pos_y[i] = params->position.y;
    store->vel_x[i] = params->velocity.x;
    store->vel_y[i] = params->velocity.y;
    store->orientation[i] = atan2f(params->velocity.y, params->velocity.x);

    if (params->diploid) {
        store->diploids[i] = *params->diploid;
        eid_diploid_express(&store->diploids[i], &store->genomes[i]);
    } else {
        store->genomes[i] = *params->genome;
        eid_genome_clamp(&store->genomes[i]);
        eid_diploid_from_haploid(&store->diploids[i], &store->genomes[i]);
    }

    if (params->brain) {
        store->brains[i] = *params->brain;
    } else {
        memset(&store->brains[i], 0, sizeof(store->brains[i]));
    }
    memset(store->nn_hidden[i], 0, sizeof(store->nn_hidden[i]));

    float init_growth = params->initial_growth;
    if (init_growth <= 0.0f) {
        init_growth = (params->generation == 0U) ? 1.0f : 0.45f;
    }
    store->growth_stage[i] = init_growth;
    eid_organism_refresh_physiology(store, i);

    store->age[i] = 0.0f;
    store->gut_food[i] = 0.0f;
    store->health[i] = 1.0f;
    store->repro_cooldown[i] = 0.0f;
    store->hunt_cooldown[i] = 0.0f;
    store->energy[i] = params->initial_energy;
    if (store->energy[i] > store->max_energy[i]) {
        store->energy[i] = store->max_energy[i];
    }
    store->lifetime_food[i] = 0.0f;
    store->offspring_count[i] = 0U;
    store->behaviour[i] = (uint8_t)EID_BEHAV_WANDER;
    store->life_stage[i] =
        (uint8_t)((params->generation > 0U) ? EID_STAGE_EMBRYO : EID_STAGE_ADULT);
    store->sleep_state[i] = 0U;

    store->infected[i] = 0U;
    store->pathogen_antigen[i] = 0.0f;
    store->infection_timer[i] = 0.0f;
    store->immune_memory[i] = -1.0f;
    store->acclimated_temp[i] = store->genomes[i].genes[EID_GENE_OPTIMAL_TEMP];
    store->induced_armor[i] = 0.0f;

    store->sensed_food[i] = 0.0f;
    store->sensed_grad_x[i] = 0.0f;
    store->sensed_grad_y[i] = 0.0f;

    store->mem_food_x[i] = 0.0f;
    store->mem_food_y[i] = 0.0f;
    store->mem_food_val[i] = 0.0f;
    store->mem_danger_x[i] = 0.0f;
    store->mem_danger_y[i] = 0.0f;
    store->mem_danger_val[i] = 0.0f;

    return h;
}

bool eid_organism_kill(eid_organism_store_t* store, eid_handle_t handle) {
    if (!store)
        return false;
    return eid_entity_pool_free(&store->pool, handle);
}

bool eid_organism_is_alive_index(const eid_organism_store_t* store, uint32_t index) {
    if (!store || index >= store->capacity)
        return false;
    return store->pool.alive[index] != 0U;
}

uint64_t eid_organism_store_hash(const eid_organism_store_t* store, uint64_t hash) {
    hash = eid_hash_u32(hash, store->pool.alive_count);
    for (uint32_t i = 0; i < store->high_water; ++i) {
        if (!store->pool.alive[i])
            continue;
        hash = eid_hash_u64(hash, store->id[i]);
        hash = eid_hash_u32(hash, store->generation[i]);
        hash = eid_hash_f32(hash, store->pos_x[i]);
        hash = eid_hash_f32(hash, store->pos_y[i]);
        hash = eid_hash_f32(hash, store->vel_x[i]);
        hash = eid_hash_f32(hash, store->vel_y[i]);
        hash = eid_hash_f32(hash, store->energy[i]);
        hash = eid_hash_f32(hash, store->growth_stage[i]);
        hash = eid_hash_f32(hash, store->age[i]);
        hash = eid_hash_u32(hash, store->infected[i]);
        hash = eid_hash_u32(hash, store->life_stage[i]);
        hash = eid_hash_u32(hash, store->sleep_state[i]);
        hash = eid_hash_u32(hash, store->offspring_count[i]);
        hash = eid_hash_f32(hash, store->acclimated_temp[i]);
        hash = eid_hash_f32(hash, store->induced_armor[i]);
        hash = eid_hash_f32(hash, store->mem_food_val[i]);
        hash = eid_hash_f32(hash, store->mem_danger_val[i]);
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            hash = eid_hash_f32(hash, store->genomes[i].genes[g]);
        }
    }
    return hash;
}
