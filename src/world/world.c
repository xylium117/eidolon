#include "eidolon/world/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static float clamp_f32(float v, float lo, float hi) {
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static float wrap_f32(float v, float period) {
    float r = fmodf(v, period);
    if (r < 0.0f) {
        r += period;
    }
    return r;
}

static uint32_t wrap_i32(int32_t v, uint32_t period) {
    int32_t p = (int32_t)period;
    int32_t r = v % p;
    if (r < 0) {
        r += p;
    }
    return (uint32_t)r;
}

static uint32_t clamp_i32(int32_t v, uint32_t max_exclusive) {
    if (v < 0) {
        return 0U;
    }
    if ((uint32_t)v >= max_exclusive) {
        return max_exclusive - 1U;
    }
    return (uint32_t)v;
}

eid_world_config_t eid_world_config_default(void) {
    eid_world_config_t cfg;
    cfg.width = 512.0f;
    cfg.height = 512.0f;
    cfg.grid_width = 64U;
    cfg.grid_height = 64U;
    cfg.boundary_mode = EID_BOUNDARY_TOROIDAL;
    cfg.diffusion_coeff = 2.0f;
    cfg.regeneration_rate = 0.08f;
    cfg.max_cell_nutrient = 20.0f;
    cfg.initial_density = 0.45f;
    cfg.temperature_base = 20.0f;
    cfg.cluster_count = 12U;
    return cfg;
}

static void populate_world_fields(eid_world_t* world, eid_rng_t* rng) {
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    float max_n = world->config.max_cell_nutrient;
    float base_n = max_n * clamp_f32(world->config.initial_density, 0.0f, 1.0f);

    for (uint32_t y = 0; y < gh; ++y) {
        for (uint32_t x = 0; x < gw; ++x) {
            uint32_t idx = y * gw + x;
            float noise = rng ? eid_rng_range_f32(rng, 0.4f, 1.1f) : 1.0f;
            world->nutrients[idx] = clamp_f32(base_n * 0.5f * noise, 0.0f, max_n);
            /* Smooth latitudinal temperature gradient. */
            float lat = (gh > 1U) ? ((float)y / (float)(gh - 1U)) : 0.5f;
            float temp_offset = (lat - 0.5f) * 16.0f;
            world->temperature[idx] = world->config.temperature_base + temp_offset;
        }
    }

    if (rng && world->config.cluster_count > 0U) {
        for (uint32_t c = 0; c < world->config.cluster_count; ++c) {
            float cx = eid_rng_range_f32(rng, 0.0f, world->config.width);
            float cy = eid_rng_range_f32(rng, 0.0f, world->config.height);
            float radius = eid_rng_range_f32(
                rng,
                world->cell_width * 2.5f,
                world->cell_width * 8.0f
            );
            float inv_two_sigma2 = 1.0f / (2.0f * radius * radius);
            float peak = max_n * eid_rng_range_f32(rng, 0.4f, 0.9f);

            for (uint32_t y = 0; y < gh; ++y) {
                float py = ((float)y + 0.5f) * world->cell_height;
                for (uint32_t x = 0; x < gw; ++x) {
                    float px = ((float)x + 0.5f) * world->cell_width;
                    eid_vec2_t d = eid_world_delta(world, eid_vec2_make(cx, cy), eid_vec2_make(px, py));
                    float dist2 = d.x * d.x + d.y * d.y;
                    float bump = peak * expf(-dist2 * inv_two_sigma2);
                    uint32_t idx = y * gw + x;
                    world->nutrients[idx] = clamp_f32(world->nutrients[idx] + bump, 0.0f, max_n);
                }
            }
        }
    }

    (void)eid_world_recompute_total_nutrients(world);
}

eid_status_t eid_world_init(eid_world_t* world, const eid_world_config_t* config, eid_rng_t* rng) {
    if (!world || !config) {
        return EID_ERR_INVALID_ARG;
    }
    if (config->width <= 0.0f || config->height <= 0.0f ||
        config->grid_width == 0U || config->grid_height == 0U ||
        config->max_cell_nutrient < 0.0f || config->diffusion_coeff < 0.0f ||
        config->regeneration_rate < 0.0f) {
        return EID_ERR_INVALID_ARG;
    }

    memset(world, 0, sizeof(*world));
    world->config = *config;
    if ((size_t)config->grid_width > (size_t)UINT32_MAX / (size_t)config->grid_height) {
        return EID_ERR_INVALID_ARG;
    }

    world->cell_count = config->grid_width * config->grid_height;
    world->cell_width = config->width / (float)config->grid_width;
    world->cell_height = config->height / (float)config->grid_height;

    world->nutrients = (float*)calloc(world->cell_count, sizeof(float));
    world->nutrients_scratch = (float*)calloc(world->cell_count, sizeof(float));
    world->temperature = (float*)calloc(world->cell_count, sizeof(float));
    if (!world->nutrients || !world->nutrients_scratch || !world->temperature) {
        eid_world_destroy(world);
        return EID_ERR_OUT_OF_MEMORY;
    }

    populate_world_fields(world, rng);
    return EID_OK;
}

void eid_world_destroy(eid_world_t* world) {
    if (!world) {
        return;
    }
    free(world->nutrients);
    free(world->nutrients_scratch);
    free(world->temperature);
    memset(world, 0, sizeof(*world));
}

void eid_world_reset(eid_world_t* world, eid_rng_t* rng) {
    if (!world || !world->nutrients) {
        return;
    }
    world->last_substeps = 0U;
    populate_world_fields(world, rng);
}

void eid_world_apply_boundary(const eid_world_t* world, eid_vec2_t* pos, eid_vec2_t* vel) {
    float w = world->config.width;
    float h = world->config.height;

    switch (world->config.boundary_mode) {
        case EID_BOUNDARY_TOROIDAL:
            pos->x = wrap_f32(pos->x, w);
            pos->y = wrap_f32(pos->y, h);
            break;

        case EID_BOUNDARY_REFLECTIVE:
            if (pos->x < 0.0f) {
                pos->x = -pos->x;
                if (vel) {
                    vel->x = fabsf(vel->x);
                }
            } else if (pos->x >= w) {
                pos->x = w - (pos->x - w) - 1e-4f;
                if (vel) {
                    vel->x = -fabsf(vel->x);
                }
            }
            if (pos->y < 0.0f) {
                pos->y = -pos->y;
                if (vel) {
                    vel->y = fabsf(vel->y);
                }
            } else if (pos->y >= h) {
                pos->y = h - (pos->y - h) - 1e-4f;
                if (vel) {
                    vel->y = -fabsf(vel->y);
                }
            }
            pos->x = clamp_f32(pos->x, 0.0f, w - 1e-4f);
            pos->y = clamp_f32(pos->y, 0.0f, h - 1e-4f);
            break;

        case EID_BOUNDARY_BOUNDED:
        default:
            if (pos->x < 0.0f) {
                pos->x = 0.0f;
                if (vel && vel->x < 0.0f) {
                    vel->x = 0.0f;
                }
            } else if (pos->x >= w) {
                pos->x = w - 1e-4f;
                if (vel && vel->x > 0.0f) {
                    vel->x = 0.0f;
                }
            }
            if (pos->y < 0.0f) {
                pos->y = 0.0f;
                if (vel && vel->y < 0.0f) {
                    vel->y = 0.0f;
                }
            } else if (pos->y >= h) {
                pos->y = h - 1e-4f;
                if (vel && vel->y > 0.0f) {
                    vel->y = 0.0f;
                }
            }
            break;
    }
}

eid_vec2_t eid_world_delta(const eid_world_t* world, eid_vec2_t a, eid_vec2_t b) {
    float dx = b.x - a.x;
    float dy = b.y - a.y;
    if (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL) {
        float half_w = 0.5f * world->config.width;
        float half_h = 0.5f * world->config.height;
        if (dx > half_w) {
            dx -= world->config.width;
        } else if (dx < -half_w) {
            dx += world->config.width;
        }
        if (dy > half_h) {
            dy -= world->config.height;
        } else if (dy < -half_h) {
            dy += world->config.height;
        }
    }
    return eid_vec2_make(dx, dy);
}

static uint32_t cell_index_coords(const eid_world_t* world, int32_t gx, int32_t gy) {
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    uint32_t wx;
    uint32_t wy;
    if (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL) {
        wx = wrap_i32(gx, gw);
        wy = wrap_i32(gy, gh);
    } else {
        wx = clamp_i32(gx, gw);
        wy = clamp_i32(gy, gh);
    }
    return wy * gw + wx;
}

uint32_t eid_world_cell_index(const eid_world_t* world, float x, float y) {
    int32_t gx = (int32_t)floorf(x / world->cell_width);
    int32_t gy = (int32_t)floorf(y / world->cell_height);
    return cell_index_coords(world, gx, gy);
}

float eid_world_sample_nutrient(const eid_world_t* world, float x, float y) {
    return world->nutrients[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_nutrient_gradient(const eid_world_t* world, float x, float y) {
    int32_t gx = (int32_t)floorf(x / world->cell_width);
    int32_t gy = (int32_t)floorf(y / world->cell_height);

    float n_right = world->nutrients[cell_index_coords(world, gx + 1, gy)];
    float n_left  = world->nutrients[cell_index_coords(world, gx - 1, gy)];
    float n_up    = world->nutrients[cell_index_coords(world, gx, gy + 1)];
    float n_down  = world->nutrients[cell_index_coords(world, gx, gy - 1)];

    float dndx = (n_right - n_left) / (2.0f * world->cell_width);
    float dndy = (n_up - n_down) / (2.0f * world->cell_height);
    return eid_vec2_make(dndx, dndy);
}

float eid_world_sample_temperature(const eid_world_t* world, float x, float y) {
    return world->temperature[eid_world_cell_index(world, x, y)];
}

float eid_world_consume_nutrient(eid_world_t* world, float x, float y, float requested) {
    if (requested <= 0.0f) {
        return 0.0f;
    }
    uint32_t idx = eid_world_cell_index(world, x, y);
    float available = world->nutrients[idx];
    float taken = (requested < available) ? requested : available;
    if (taken < 0.0f) {
        taken = 0.0f;
    }
    world->nutrients[idx] = available - taken;
    if (world->nutrients[idx] < 0.0f) {
        world->nutrients[idx] = 0.0f;
    }
    world->total_nutrients -= (double)taken;
    if (world->total_nutrients < 0.0) {
        world->total_nutrients = 0.0;
    }
    return taken;
}

void eid_world_deposit_nutrient(eid_world_t* world, float x, float y, float amount) {
    if (amount <= 0.0f) {
        return;
    }
    uint32_t idx = eid_world_cell_index(world, x, y);
    float prev = world->nutrients[idx];
    float next = prev + amount;
    if (next > world->config.max_cell_nutrient) {
        next = world->config.max_cell_nutrient;
    }
    world->nutrients[idx] = next;
    world->total_nutrients += (double)(next - prev);
}

void eid_world_diffuse_nutrients(eid_world_t* world, float dt) {
    if (dt <= 0.0f || world->config.diffusion_coeff <= 0.0f) {
        world->last_substeps = 0U;
        return;
    }

    float dx = (world->cell_width < world->cell_height) ? world->cell_width : world->cell_height;
    float dx2 = dx * dx;
    float raw_lambda = (world->config.diffusion_coeff * dt) / dx2;

    /* Explicit 2D 5-point stencil requires 0 <= lambda <= 0.25. Use 0.20 safety margin. */
    const float safe_lambda = 0.20f;
    uint32_t substeps = 1U;
    if (raw_lambda > safe_lambda) {
        substeps = (uint32_t)ceilf(raw_lambda / safe_lambda);
    }
    if (substeps > 64U) {
        substeps = 64U;
    }

    float lambda = raw_lambda / (float)substeps;
    if (lambda > 0.249f) {
        lambda = 0.249f;
    }

    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    float max_n = world->config.max_cell_nutrient;
    bool toroidal = (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL);

    for (uint32_t step = 0; step < substeps; ++step) {
        const float* src = world->nutrients;
        float* dst = world->nutrients_scratch;

        for (uint32_t y = 0; y < gh; ++y) {
            uint32_t y_up = toroidal ? ((y + 1U == gh) ? 0U : y + 1U)
                                     : ((y + 1U == gh) ? y : y + 1U);
            uint32_t y_dn = toroidal ? ((y == 0U) ? gh - 1U : y - 1U)
                                     : ((y == 0U) ? 0U : y - 1U);
            for (uint32_t x = 0; x < gw; ++x) {
                uint32_t x_rt = toroidal ? ((x + 1U == gw) ? 0U : x + 1U)
                                         : ((x + 1U == gw) ? x : x + 1U);
                uint32_t x_lt = toroidal ? ((x == 0U) ? gw - 1U : x - 1U)
                                         : ((x == 0U) ? 0U : x - 1U);

                float center = src[y * gw + x];
                float laplacian =
                    src[y * gw + x_rt] +
                    src[y * gw + x_lt] +
                    src[y_up * gw + x] +
                    src[y_dn * gw + x] -
                    4.0f * center;

                float updated = center + lambda * laplacian;
                dst[y * gw + x] = clamp_f32(updated, 0.0f, max_n);
            }
        }

        /* Swap double buffers. */
        float* tmp = world->nutrients;
        world->nutrients = world->nutrients_scratch;
        world->nutrients_scratch = tmp;
    }

    world->last_substeps = substeps;
}

void eid_world_regenerate_nutrients(eid_world_t* world, float dt) {
    if (dt <= 0.0f || world->config.regeneration_rate <= 0.0f) {
        return;
    }
    float max_n = world->config.max_cell_nutrient;
    float r = world->config.regeneration_rate;
    double sum = 0.0;

    for (uint32_t i = 0; i < world->cell_count; ++i) {
        float n = world->nutrients[i];
        /* Bounded logistic-like recovery with small floor so empty cells can regrow. */
        float headroom = (max_n > 0.0f) ? (1.0f - n / max_n) : 0.0f;
        float growth = r * headroom * (n + 0.25f) * dt;
        float next = clamp_f32(n + growth, 0.0f, max_n);
        world->nutrients[i] = next;
        sum += (double)next;
    }
    world->total_nutrients = sum;
}

double eid_world_recompute_total_nutrients(eid_world_t* world) {
    double sum = 0.0;
    for (uint32_t i = 0; i < world->cell_count; ++i) {
        sum += (double)world->nutrients[i];
    }
    world->total_nutrients = sum;
    return sum;
}

#include "eidolon/core/hash.h"

uint64_t eid_world_hash(const eid_world_t* world, uint64_t hash) {
    hash = eid_hash_u32(hash, world->config.grid_width);
    hash = eid_hash_u32(hash, world->config.grid_height);
    for (uint32_t i = 0; i < world->cell_count; ++i) {
        hash = eid_hash_f32(hash, world->nutrients[i]);
    }
    return hash;
}
