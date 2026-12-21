#include "eidolon/core/rng.h"

#include <math.h>

#define EID_TWO_PI 6.28318530717958647692f

void eid_rng_seed(eid_rng_t* rng, uint64_t seed, uint64_t stream_id) {
    rng->state = 0U;
    rng->inc = (stream_id << 1U) | 1U;
    rng->has_spare_gaussian = false;
    rng->spare_gaussian = 0.0f;
    (void)eid_rng_next_u32(rng);
    rng->state += seed;
    (void)eid_rng_next_u32(rng);
}

uint32_t eid_rng_next_u32(eid_rng_t* rng) {
    uint64_t oldstate = rng->state;
    rng->state = oldstate * 6364136223846793005ULL + rng->inc;
    uint32_t xorshifted = (uint32_t)(((oldstate >> 18U) ^ oldstate) >> 27U);
    uint32_t rot = (uint32_t)(oldstate >> 59U);
    return (xorshifted >> rot) | (xorshifted << ((0U - rot) & 31U));
}

uint32_t eid_rng_bounded_u32(eid_rng_t* rng, uint32_t bound) {
    if (bound <= 1U) {
        return 0U;
    }
    /* Lemire / rejection threshold to eliminate modulo bias. */
    uint32_t threshold = (0U - bound) % bound;
    for (;;) {
        uint32_t r = eid_rng_next_u32(rng);
        if (r >= threshold) {
            return r % bound;
        }
    }
}

float eid_rng_float01(eid_rng_t* rng) {
    /* Top 24 bits mapped uniformly into [0.0f, 1.0f). */
    return (float)(eid_rng_next_u32(rng) >> 8U) * (1.0f / 16777216.0f);
}

float eid_rng_range_f32(eid_rng_t* rng, float min_val, float max_val) {
    return min_val + (max_val - min_val) * eid_rng_float01(rng);
}

float eid_rng_gaussian(eid_rng_t* rng, float mean, float stddev) {
    if (stddev <= 0.0f) {
        return mean;
    }
    if (rng->has_spare_gaussian) {
        rng->has_spare_gaussian = false;
        return mean + stddev * rng->spare_gaussian;
    }

    float u1 = eid_rng_float01(rng);
    while (u1 < 1e-7f) {
        u1 = eid_rng_float01(rng);
    }
    float u2 = eid_rng_float01(rng);

    float mag = sqrtf(-2.0f * logf(u1));
    float z0 = mag * cosf(EID_TWO_PI * u2);
    float z1 = mag * sinf(EID_TWO_PI * u2);

    rng->spare_gaussian = z1;
    rng->has_spare_gaussian = true;
    return mean + stddev * z0;
}

void eid_rng_streams_init(eid_rng_streams_t* streams, uint64_t master_seed) {
    eid_rng_seed(&streams->world, master_seed, 1ULL);
    eid_rng_seed(&streams->init, master_seed, 2ULL);
    eid_rng_seed(&streams->mutation, master_seed, 3ULL);
    eid_rng_seed(&streams->reproduction, master_seed, 4ULL);
    eid_rng_seed(&streams->events, master_seed, 5ULL);
    eid_rng_seed(&streams->behaviour, master_seed, 6ULL);
}
