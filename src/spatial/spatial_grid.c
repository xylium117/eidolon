#include "eidolon/spatial/spatial_grid.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int32_t wrap_idx(int32_t v, uint32_t period) {
    int32_t p = (int32_t)period;
    int32_t r = v % p;
    if (r < 0)
        r += p;
    return r;
}

eid_status_t eid_spatial_grid_init(eid_spatial_grid_t* grid, float world_w, float world_h,
                                   uint32_t cols, uint32_t rows, uint32_t organism_capacity) {
    if (!grid || world_w <= 0.0f || world_h <= 0.0f || cols == 0U || rows == 0U ||
        organism_capacity == 0U) {
        return EID_ERR_INVALID_ARG;
    }
    memset(grid, 0, sizeof(*grid));
    grid->world_w = world_w;
    grid->world_h = world_h;
    grid->cols = cols;
    grid->rows = rows;
    grid->cell_count = cols * rows;
    grid->cell_w = world_w / (float)cols;
    grid->cell_h = world_h / (float)rows;
    grid->organism_capacity = organism_capacity;

    grid->cell_head = (uint32_t*)malloc(grid->cell_count * sizeof(uint32_t));
    grid->next = (uint32_t*)malloc(organism_capacity * sizeof(uint32_t));
    if (!grid->cell_head || !grid->next) {
        eid_spatial_grid_destroy(grid);
        return EID_ERR_OUT_OF_MEMORY;
    }
    for (uint32_t i = 0; i < grid->cell_count; ++i) {
        grid->cell_head[i] = EIDOLON_INVALID_INDEX;
    }
    for (uint32_t i = 0; i < organism_capacity; ++i) {
        grid->next[i] = EIDOLON_INVALID_INDEX;
    }
    return EID_OK;
}

void eid_spatial_grid_destroy(eid_spatial_grid_t* grid) {
    if (!grid)
        return;
    free(grid->cell_head);
    free(grid->next);
    memset(grid, 0, sizeof(*grid));
}

void eid_spatial_grid_rebuild(eid_spatial_grid_t* grid, const eid_organism_store_t* store) {
    if (!grid || !store)
        return;
    for (uint32_t i = 0; i < grid->cell_count; ++i) {
        grid->cell_head[i] = EIDOLON_INVALID_INDEX;
    }

    uint32_t limit = store->high_water;
    if (limit > grid->organism_capacity) {
        limit = grid->organism_capacity;
    }

    for (uint32_t i = 0; i < limit; ++i) {
        if (!store->pool.alive[i])
            continue;
        int32_t cx = (int32_t)floorf(store->pos_x[i] / grid->cell_w);
        int32_t cy = (int32_t)floorf(store->pos_y[i] / grid->cell_h);
        uint32_t wx = (uint32_t)wrap_idx(cx, grid->cols);
        uint32_t wy = (uint32_t)wrap_idx(cy, grid->rows);
        uint32_t cell = wy * grid->cols + wx;
        grid->next[i] = grid->cell_head[cell];
        grid->cell_head[cell] = i;
    }
}

uint32_t eid_spatial_grid_query_radius(const eid_spatial_grid_t* grid, const eid_world_t* world,
                                       const eid_organism_store_t* store, float x, float y,
                                       float radius, uint32_t exclude_index, uint32_t* out_indices,
                                       uint32_t max_results) {
    if (!grid || !world || !store || !out_indices || max_results == 0U || radius <= 0.0f) {
        return 0U;
    }

    int32_t min_cx = (int32_t)floorf((x - radius) / grid->cell_w);
    int32_t max_cx = (int32_t)floorf((x + radius) / grid->cell_w);
    int32_t min_cy = (int32_t)floorf((y - radius) / grid->cell_h);
    int32_t max_cy = (int32_t)floorf((y + radius) / grid->cell_h);

    /* Cap span to full grid to avoid double-visiting cells on huge queries. */
    if ((uint32_t)(max_cx - min_cx + 1) > grid->cols) {
        min_cx = 0;
        max_cx = (int32_t)grid->cols - 1;
    }
    if ((uint32_t)(max_cy - min_cy + 1) > grid->rows) {
        min_cy = 0;
        max_cy = (int32_t)grid->rows - 1;
    }

    bool toroidal = (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL);
    float r2 = radius * radius;
    uint32_t found = 0U;
    eid_vec2_t q = eid_vec2_make(x, y);

    for (int32_t cy = min_cy; cy <= max_cy && found < max_results; ++cy) {
        if (!toroidal && (cy < 0 || (uint32_t)cy >= grid->rows))
            continue;
        uint32_t wy = (uint32_t)wrap_idx(cy, grid->rows);
        for (int32_t cx = min_cx; cx <= max_cx && found < max_results; ++cx) {
            if (!toroidal && (cx < 0 || (uint32_t)cx >= grid->cols))
                continue;
            uint32_t wx = (uint32_t)wrap_idx(cx, grid->cols);
            uint32_t idx = grid->cell_head[wy * grid->cols + wx];
            while (idx != EIDOLON_INVALID_INDEX && found < max_results) {
                if (idx != exclude_index && store->pool.alive[idx]) {
                    eid_vec2_t d = eid_world_delta(
                        world, q, eid_vec2_make(store->pos_x[idx], store->pos_y[idx]));
                    if (d.x * d.x + d.y * d.y <= r2) {
                        out_indices[found++] = idx;
                    }
                }
                idx = grid->next[idx];
            }
        }
    }
    return found;
}
