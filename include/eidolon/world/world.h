#ifndef EIDOLON_WORLD_WORLD_H
#define EIDOLON_WORLD_WORLD_H

#include <stdint.h>
#include "eidolon/core/rng.h"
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
    float regeneration_rate;    /* Base logistic/linear regen rate */
    float max_cell_nutrient;    /* Carrying capacity per cell */
    float initial_density;      /* Mean initial nutrient fraction [0, 1] */
    float temperature_base;     /* Ambient world temperature */
    uint32_t cluster_count;     /* Number of Gaussian nutrient clusters */
    float toxicity_diffusion;   /* Diffusion coeff for toxicity field */
    float toxicity_decay;       /* Exponential decay rate per second */
    float pheromone_diffusion;  /* Diffusion coeff for chemical pheromone field */
    float pheromone_decay;      /* Exponential decay rate per second */
} eid_world_config_t;

typedef struct eid_world {
    eid_world_config_t config;
    uint32_t cell_count;
    float cell_width;
    float cell_height;
    float* nutrients;           /* Primary food/nutrient field [0, max_cell_nutrient] */
    float* nutrients_scratch;   /* Reusable double buffer for explicit diffusion */
    float* temperature;         /* Spatial temperature field */
    float* toxicity;            /* Environmental toxicity field [0, 1] */
    float* pheromone;           /* Chemical signalling pheromone field [0, 1] */
    uint32_t last_substeps;     /* Substeps used in last diffusion update */
    double total_nutrients;     /* Cached sum of nutrient field */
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

float eid_world_consume_nutrient(eid_world_t* world, float x, float y, float requested);
void eid_world_deposit_nutrient(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_toxicity(eid_world_t* world, float x, float y, float amount);
void eid_world_deposit_pheromone(eid_world_t* world, float x, float y, float amount);

/**
 * Interactive brush helpers for GUI painting (radius in world units).
 */
void eid_world_paint_nutrient(eid_world_t* world, float x, float y, float radius, float amount);
void eid_world_paint_toxicity(eid_world_t* world, float x, float y, float radius, float amount);

/**
 * Runs explicit 2D 5-point diffusion with automatic substepping so that
 * 0 <= lambda <= 0.25 holds strictly for numerical stability.
 */
void eid_world_diffuse_nutrients(eid_world_t* world, float dt);
void eid_world_update_secondary_fields(eid_world_t* world, float dt);
void eid_world_regenerate_nutrients(eid_world_t* world, float dt);

double eid_world_recompute_total_nutrients(eid_world_t* world);
uint64_t eid_world_hash(const eid_world_t* world, uint64_t hash);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_WORLD_WORLD_H */
