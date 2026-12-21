#ifndef EIDOLON_CORE_RNG_H
#define EIDOLON_CORE_RNG_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Deterministic PCG32 pseudo-random number generator state.
 * Each subsystem uses its own independent stream to guarantee reproducibility.
 */
typedef struct eid_rng {
    uint64_t state;
    uint64_t inc;
    bool has_spare_gaussian;
    float spare_gaussian;
} eid_rng_t;

typedef struct eid_rng_streams {
    eid_rng_t world;
    eid_rng_t init;
    eid_rng_t mutation;
    eid_rng_t reproduction;
    eid_rng_t events;
    eid_rng_t behaviour;
} eid_rng_streams_t;

void eid_rng_seed(eid_rng_t* rng, uint64_t seed, uint64_t stream_id);
uint32_t eid_rng_next_u32(eid_rng_t* rng);
uint32_t eid_rng_bounded_u32(eid_rng_t* rng, uint32_t bound);
float eid_rng_float01(eid_rng_t* rng);
float eid_rng_range_f32(eid_rng_t* rng, float min_val, float max_val);
float eid_rng_gaussian(eid_rng_t* rng, float mean, float stddev);

void eid_rng_streams_init(eid_rng_streams_t* streams, uint64_t master_seed);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_RNG_H */
