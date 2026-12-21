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
} eid_world_config_t;

typedef struct eid_world {
    eid_world_config_t config;
    uint32_t cell_count;
    float cell_width;
    float cell_height;
    float* nutrients;           /* Primary food/nutrient field */
    float* nutrients_scratch;   /* Double buffer for explicit diffusion */
    float* temperature;         /* Spatial temperature field */
    uint32_t last_substeps;     /* Substeps used in last diffusion update */
    double total_nutrients;     /* Cached sum of nutrient field */
} eid_world_t;

eid_world_config_t eid_world_config_default(void);
eid_status_t eid_world_init(eid_world_t* world, const eid_world_config_t* config, eid_rng_t* rng);
void eid_world_destroy(eid_world_t* world);
void eid_world_reset(eid_world_t* world, eid_rng_t* rng);

/**
 * Applies configured boundary conditions to position and velocity.
 */
void eid_world_apply_boundary(const eid_world_t* world, eid_vec2_t* pos, eid_vec2_t* vel);

/**
 * Computes shortest toroidal or Euclidean delta vector from a to b.
 */
eid_vec2_t eid_world_delta(const eid_world_t* world, eid_vec2_t a, eid_vec2_t b);

/**
 * Maps continuous world coordinates to grid cell indices (clamped/wrapped).
 */
uint32_t eid_world_cell_index(const eid_world_t* world, float x, float y);

/**
 * Samples nutrient concentration at world coordinates.
 */
float eid_world_sample_nutrient(const eid_world_t* world, float x, float y);

/**
 * Estimates nutrient gradient (dN/dx, dN/dy) at world coordinates via central differences.
 */
eid_vec2_t eid_world_nutrient_gradient(const eid_world_t* world, float x, float y);

/**
 * Samples local temperature at world coordinates.
 */
float eid_world_sample_temperature(const eid_world_t* world, float x, float y);

/**
 * Consumes up to `requested` nutrients from the cell at (x, y).
 * Guarantees non-negative cell nutrient values and returns the actual amount consumed.
 */
float eid_world_consume_nutrient(eid_world_t* world, float x, float y, float requested);

/**
 * Deposits recycled biomass nutrients into the cell at (x, y).
 */
void eid_world_deposit_nutrient(eid_world_t* world, float x, float y, float amount);

/**
 * Runs explicit 2D 5-point diffusion with automatic substepping so that
 * 0 <= lambda <= 0.25 holds strictly for numerical stability.
 */
void eid_world_diffuse_nutrients(eid_world_t* world, float dt);

/**
 * Applies logistic-bounded nutrient regeneration across all cells.
 */
void eid_world_regenerate_nutrients(eid_world_t* world, float dt);

/**
 * Updates total nutrient sum and returns it.
 */
double eid_world_recompute_total_nutrients(eid_world_t* world);

/**
 * Hashes world nutrient field into an existing FNV-1a hash.
 */
uint64_t eid_world_hash(const eid_world_t* world, uint64_t hash);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_WORLD_WORLD_H */
