#ifndef EIDOLON_RENDERING_GPU_COMPUTE_H
#define EIDOLON_RENDERING_GPU_COMPUTE_H

#include <stdbool.h>
#include <stdint.h>

#include "eidolon/rendering/render_state.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_gpu_compute eid_gpu_compute_t;

typedef struct eid_gpu_compute_bench {
    bool ok;
    uint32_t cells;
    uint32_t organisms;
    double field_ms;
    double density_ms;
} eid_gpu_compute_bench_t;

bool eid_gpu_compute_supported(void);

eid_gpu_compute_t* eid_gpu_compute_create(uint32_t grid_w, uint32_t grid_h, uint32_t max_organisms);

void eid_gpu_compute_destroy(eid_gpu_compute_t* ctx);

bool eid_gpu_compute_diffuse_field(eid_gpu_compute_t* ctx, float* host_field, float coeff,
                                   float decay, float max_val, float cell_w, float cell_h,
                                   bool toroidal, float dt);

bool eid_gpu_compute_splat_density(eid_gpu_compute_t* ctx, const eid_organism_instance_t* instances,
                                   uint32_t count, float world_w, float world_h,
                                   uint32_t out_r32f_tex);

eid_gpu_compute_bench_t eid_gpu_compute_run_500k_bench(eid_gpu_compute_t* ctx);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_RENDERING_GPU_COMPUTE_H */
