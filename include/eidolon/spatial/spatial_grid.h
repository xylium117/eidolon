#ifndef EIDOLON_SPATIAL_GRID_H
#define EIDOLON_SPATIAL_GRID_H

#include "eidolon/core/types.h"
#include "eidolon/organism/organism.h"
#include "eidolon/world/world.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Uniform spatial partitioning grid using flat linked-list head/next arrays.
 * Zero heap allocations per tick; supports toroidal wrapping.
 */
typedef struct eid_spatial_grid {
    float world_w;
    float world_h;
    float cell_w;
    float cell_h;
    uint32_t cols;
    uint32_t rows;
    uint32_t cell_count;
    uint32_t organism_capacity;
    uint32_t* cell_head; /* size: cell_count, initialized to EIDOLON_INVALID_INDEX */
    uint32_t* next;      /* size: organism_capacity */
} eid_spatial_grid_t;

eid_status_t eid_spatial_grid_init(eid_spatial_grid_t* grid, float world_w, float world_h,
                                   uint32_t cols, uint32_t rows, uint32_t organism_capacity);
void eid_spatial_grid_destroy(eid_spatial_grid_t* grid);

void eid_spatial_grid_rebuild(eid_spatial_grid_t* grid, const eid_organism_store_t* store);

/**
 * Queries up to `max_results` alive organism indices within `radius` of (x, y).
 * Respects world boundary mode (toroidal shortest distance).
 * Returns the number of indices written to `out_indices`.
 */
uint32_t eid_spatial_grid_query_radius(const eid_spatial_grid_t* grid, const eid_world_t* world,
                                       const eid_organism_store_t* store, float x, float y,
                                       float radius, uint32_t exclude_index, uint32_t* out_indices,
                                       uint32_t max_results);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_SPATIAL_GRID_H */
