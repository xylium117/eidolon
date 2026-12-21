#ifndef EIDOLON_WORLD_WORLD_H
#define EIDOLON_WORLD_WORLD_H

#include <stdint.h>
#include "eidolon/core/rng.h"
#include "eidolon/core/thread_pool.h"
#include "eidolon/core/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_world_config {
    float width;
    float height;
    uint32_t grid_width;
    uint32_t grid_height;
    eid_boundary_mode_t boundary_mode;
    float diffusion_coeff;      /* D_N in dN/dt = D_N * laplacian(N) + R - C */
    float regeneration_rate;    /* Base autotroph/nutrient photosynthetic growth rate */
    float max_cell_nutrient;    /* Carrying capacity per cell */
    float initial_density;      /* Mean initial nutrient fraction [0, 1] */
    float temperature_base;     /* Ambient world temperature (deg C) */
    uint32_t cluster_count;     /* Number of Gaussian nutrient clusters */
    float toxicity_diffusion;   /* Diffusion coeff for toxicity field */
    float toxicity_decay;       /* Exponential decay rate per second */
    float pheromone_diffusion;  /* Diffusion coeff for chemical pheromone field */
    float pheromone_decay;      /* Exponential decay rate per second */
    /* Biological Realism v2 climate & terrain */
    float seasonal_amplitude;   /* Seasonal temperature swing (+/- deg C) */
    float season_period_sec;    /* Full year length in simulation seconds */
    float day_period_sec;       /* Full day-night cycle in simulation seconds */
    float carrion_decay_rate;   /* Rate at which carrion mineralizes into nutrients */
} eid_world_config_t;

typedef struct eid_world {
    eid_world_config_t config;
    uint32_t cell_count;
    float cell_width;
    float cell_height;
    float* nutrients;           /* Autotroph / plant biomass field [0, max_cell_nutrient] */
    float* nutrients_scratch;   /* Reusable double buffer for explicit diffusion */
    float* temperature;         /* Spatial base temperature field (deg C) */
    float* toxicity;            /* Environmental toxicity field [0, 1] */
    float* pheromone;           /* Chemical signalling pheromone field [0, 1] */
    float* carrion;             /* Decaying carcass biomass field [0, max_cell_nutrient] */
    float* plankton;            /* Aquatic phytoplankton in water basins [0, max_cell_nutrient] */
    float* alarm_pheromone;     /* Fast-decaying danger alarm signal [0, 1] */
    float* elevation;           /* Procedural fBM terrain height [0, 1] (<0.30 = water, >0.80 = ridge) */
    float* moisture;            /* Biome moisture [0, 1] driving photosynthesis */
    float* microbes;            /* Soil microbial decomposer biomass [0, 1] */
    float* flow_x;              /* Downhill water/river current X [-1, 1] */
    float* flow_y;              /* Downhill water/river current Y [-1, 1] */
    float* shrubs;              /* Hardy woody shrubs [0, max_cell_nutrient] */
    float* fruits;              /* Seasonal fruit/nectar biomass [0, max_cell_nutrient * 0.5] */
    float storm_x;              /* Moving weather front center X (world units) */
    float storm_y;              /* Moving weather front center Y (world units) */
    float storm_radius;         /* Moving weather front radius (world units) */
    float current_light;        /* Global photosynthetic sunlight [0.15, 1.0] (day/night + season) */
    float seasonal_temp_offset; /* Current seasonal temperature delta (deg C) */
    float season_phase;         /* [0, 1) position in year */
    float day_phase;            /* [0, 1) position in day */
    float oxygen;               /* Atmospheric O2 fraction (nominal 0.21) */
    float co2;                  /* Atmospheric CO2 fraction (nominal 0.04) */
    float rainfall;             /* Seasonal precipitation multiplier [0.65, 1.35] */
    float epoch_temp_offset;    /* Long-term glacial/interglacial temperature shift (deg C) */
    float sea_level;            /* Dynamic ocean elevation threshold [0.23, 0.36] */
    float volcanic_activity;    /* Periodic volcanic pulse intensity [0, 1] */
    uint32_t epoch_index;       /* Current geological epoch counter */
    uint32_t last_substeps;     /* Substeps used in last diffusion update */
    double total_nutrients;     /* Cached sum of nutrient field */
    double total_carrion;       /* Cached sum of carrion field */
    double total_plankton;      /* Cached sum of plankton field */
} eid_world_t;

eid_world_config_t eid_world_config_default(void);
eid_status_t eid_world_init(eid_world_t* world, const eid_world_config_t* config, eid_rng_t* rng);
void eid_world_destroy(eid_world_t* world);
void eid_world_reset(eid_world_t* world, eid_rng_t* rng);

void eid_world_apply_boundary(const eid_world_t* world, eid_vec2_t* pos, eid_vec2_t* vel);
eid_vec2_t eid_world_delta(const eid_world_t* world, eid_vec2_t a, eid_vec2_t b);
uint32_t eid_world_cell_index(const eid_world_t* world, float x, float y);

float eid_world_sample_nutrient(const eid_world_t* world, float x, float y);
eid_vec2_t eid_world_nutrient_gradient(const eid_world_t* world, float x, float y);
float eid_world_sample_temperature(const eid_world_t* world, float x, float y);
float eid_world_sample_toxicity(const eid_world_t* world, float x, float y);
float eid_world_sample_pheromone(const eid_world_t* world, float x, float y);
eid_vec2_t eid_world_pheromone_gradient(const eid_world_t* world, float x, float y);
float eid_world_sample_carrion(const eid_world_t* world, float x, float y);
eid_vec2_t eid_world_carrion_gradient(const eid_world_t* world, float x, float y);
float eid_world_sample_plankton(const eid_world_t* world, float x, float y);
eid_vec2_t eid_world_plankton_gradient(const eid_world_t* world, float x, float y);
float eid_world_sample_alarm(const eid_world_t* world, float x, float y);
eid_vec2_t eid_world_alarm_gradient(const eid_world_t* world, float x, float y);
float eid_world_sample_elevation(const eid_world_t* world, float x, float y);
float eid_world_sample_microbes(const eid_world_t* world, float x, float y);
eid_vec2_t eid_world_sample_flow(const eid_world_t* world, float x, float y);
void eid_world_compute_flow(eid_world_t* world);
bool eid_world_is_water(const eid_world_t* world, float x, float y);
bool eid_world_is_mountain(const eid_world_t* world, float x, float y);

float eid_world_consume_nutrient(eid_world_t* world, float x, float y, float requested);
float eid_world_consume_plankton(eid_world_t* world, float x, float y, float requested);
float eid_world_consume_carrion(eid_world_t* world, float x, float y, float requested);
float eid_world_sample_shrubs(const eid_world_t* world, float x, float y);
float eid_world_sample_fruits(const eid_world_t* world, float x, float y);
float eid_world_consume_shrubs(eid_world_t* world, float x, float y, float requested);
float eid_world_consume_fruits(eid_world_t* world, float x, float y, float requested);
void eid_world_deposit_seed(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_nutrient(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_carrion(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_toxicity(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_pheromone(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_alarm(eid_world_t* world, float x, float y, float amount);

void eid_world_paint_nutrient(eid_world_t* world, float x, float y, float radius, float amount);
void eid_world_paint_toxicity(eid_world_t* world, float x, float y, float radius, float amount);

void eid_world_update_climate(eid_world_t* world, double elapsed_time);
void eid_world_diffuse_nutrients(eid_world_t* world, float dt);
void eid_world_update_secondary_fields(eid_world_t* world, float dt);
void eid_world_regenerate_nutrients(eid_world_t* world, float dt);
void eid_world_regenerate_nutrients_parallel(eid_world_t* world, float dt, eid_thread_pool_t* pool);

double eid_world_recompute_total_nutrients(eid_world_t* world);
uint64_t eid_world_hash(const eid_world_t* world, uint64_t hash);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_WORLD_WORLD_H */
