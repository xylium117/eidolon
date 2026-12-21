#ifndef EIDOLON_CORE_SIMULATION_H
#define EIDOLON_CORE_SIMULATION_H

#include <stdbool.h>
#include <stdint.h>

#include "eidolon/analytics/analytics.h"
#include "eidolon/analytics/lineage.h"
#include "eidolon/core/rng.h"
#include "eidolon/core/thread_pool.h"
#include "eidolon/core/timestep.h"
#include "eidolon/core/types.h"
#include "eidolon/ecology/food_web.h"
#include "eidolon/genetics/genome.h"
#include "eidolon/genetics/speciation.h"
#include "eidolon/organism/organism.h"
#include "eidolon/spatial/spatial_grid.h"
#include "eidolon/world/world.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_metabolism_config {
    float movement_coeff;       /* k_m in C_move = k_m * M^alpha * |v|^beta */
    float mass_exponent;        /* alpha */
    float speed_exponent;       /* beta */
    float sensory_coeff;        /* Metabolic cost per unit sensory radius per second */
    float consumption_rate;     /* Base food intake rate per unit body size per second */
    float nutrient_energy_gain; /* Energy gained per unit digested nutrient */
    float recycle_fraction;     /* Fraction of dead biomass deposited as carrion/nutrients */
    float repro_energy_cost;    /* Overhead energy fraction lost during reproduction */
} eid_metabolism_config_t;

typedef struct eid_sim_config {
    uint64_t seed;
    double tick_rate_hz;
    uint32_t initial_population;
    uint32_t max_population;
    float initial_energy;
    bool mutation_enabled;
    bool recycling_enabled;
    bool predation_enabled;
    bool pheromones_enabled;
    bool sexual_reproduction;
    bool pathogens_enabled;
    bool seasons_enabled;
    bool use_neural_brains;
    bool fast_realtime_mode; /* Skip per-tick state_hash & gene variance in GUI */
    bool gpu_compute_fields; /* Offload nutrient reaction-diffusion to GL 4.5 compute */
    float initial_predator_fraction;
    float speciation_threshold;
    uint32_t worker_threads;
    eid_world_config_t world;
    eid_mutation_params_t mutation;
    eid_metabolism_config_t metabolism;
} eid_sim_config_t;

typedef struct eid_sim_stats {
    uint64_t tick;
    uint32_t population;
    uint32_t herbivore_count;
    uint32_t predator_count;
    uint32_t scavenger_count;
    uint32_t symbiont_count;
    uint32_t parasite_count;
    uint32_t infected_count;
    uint32_t active_species;
    uint32_t total_species;
    uint64_t total_births;
    uint64_t sexual_births;
    uint64_t symbiosis_events;
    uint64_t parasitism_events;
    uint64_t total_deaths;
    uint64_t deaths_starvation;
    uint64_t deaths_age;
    uint64_t deaths_predation;
    uint64_t deaths_toxicity;
    uint64_t deaths_disease;
    uint64_t total_mutations;
    uint32_t ticks_births;
    uint32_t ticks_deaths;
    double total_organism_energy;
    double total_world_nutrients;
    double total_world_carrion;
    float current_light;
    float seasonal_temp_offset;
    float oxygen;
    float co2;
    float rainfall;
    float epoch_temp_offset;
    float sea_level;
    float volcanic_activity;
    uint32_t epoch_index;
    float mean_generation;
    float mean_age;
    float mean_speed;
    float mean_body_size;
    float mean_efficiency;
    float mean_sensory_radius;
    float genetic_variance;
    float species_entropy;
    uint32_t emergence_flags;
    uint64_t state_hash;
} eid_sim_stats_t;

typedef struct eid_simulation {
    eid_sim_config_t config;
    eid_rng_streams_t rng;
    eid_timestep_t timestep;
    eid_world_t world;
    eid_organism_store_t organisms;
    eid_spatial_grid_t spatial_grid;
    eid_species_registry_t species;
    eid_analytics_report_t analytics;
    eid_lineage_log_t lineage;
    eid_food_web_t food_web;
    eid_sim_stats_t stats;

    /* Zero-allocation per-tick scratch buffers */
    uint32_t* hunt_target;
    float* next_pos_x;
    float* next_pos_y;
    float* next_vel_x;
    float* next_vel_y;
    uint32_t* repro_queue;
    uint32_t repro_queue_capacity;

    eid_thread_pool_t* thread_pool;
    bool paused;
} eid_simulation_t;

eid_metabolism_config_t eid_metabolism_config_default(void);
eid_sim_config_t eid_sim_config_default(void);
eid_status_t eid_sim_config_validate(const eid_sim_config_t* config);

eid_status_t eid_simulation_init(eid_simulation_t* sim, const eid_sim_config_t* config);
void eid_simulation_destroy(eid_simulation_t* sim);
void eid_simulation_reset(eid_simulation_t* sim);
void eid_simulation_set_threads(eid_simulation_t* sim, uint32_t num_threads);

/**
 * Interactive spawn helper:
 *   guild 0 = herbivore, 1 = predator, 2 = scavenger/detritivore
 */
eid_handle_t eid_simulation_spawn_guild(eid_simulation_t* sim, float x, float y, int guild);

eid_handle_t eid_simulation_spawn_at(eid_simulation_t* sim, float x, float y, bool predator);

void eid_simulation_step(eid_simulation_t* sim);
uint64_t eid_simulation_state_hash(const eid_simulation_t* sim);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_SIMULATION_H */
