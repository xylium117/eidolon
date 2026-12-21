#include "eidolon/world/world.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/core/hash.h"

#define EID_WORLD_TWO_PI 6.28318530717958647692f

static float clamp_f32(float v, float lo, float hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

static float wrap_f32(float v, float period) {
    float r = fmodf(v, period);
    if (r < 0.0f)
        r += period;
    return r;
}

static uint32_t wrap_i32(int32_t v, uint32_t period) {
    int32_t p = (int32_t)period;
    int32_t r = v % p;
    if (r < 0)
        r += p;
    return (uint32_t)r;
}

static uint32_t clamp_i32(int32_t v, uint32_t max_exclusive) {
    if (v < 0)
        return 0U;
    if ((uint32_t)v >= max_exclusive)
        return max_exclusive - 1U;
    return (uint32_t)v;
}

/* Deterministic 2D value noise + fBM for procedural planetary elevation & biomes. */
static float hash2d_f32(int32_t ix, int32_t iy, uint32_t seed) {
    uint32_t h = (uint32_t)(ix * 374761393 + iy * 668265263) ^ (seed * 1442695041U);
    h = (h ^ (h >> 13U)) * 1274126177U;
    h ^= h >> 16U;
    return (float)(h & 0xFFFFFFU) * (1.0f / 16777216.0f);
}

static float smooth_noise2d(float x, float y, uint32_t seed) {
    int32_t ix = (int32_t)floorf(x);
    int32_t iy = (int32_t)floorf(y);
    float fx = x - (float)ix;
    float fy = y - (float)iy;
    float ux = fx * fx * (3.0f - 2.0f * fx);
    float uy = fy * fy * (3.0f - 2.0f * fy);

    float a = hash2d_f32(ix, iy, seed);
    float b = hash2d_f32(ix + 1, iy, seed);
    float c = hash2d_f32(ix, iy + 1, seed);
    float d = hash2d_f32(ix + 1, iy + 1, seed);
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy;
}

static float fbm2d(float x, float y, uint32_t seed) {
    float val = 0.0f;
    float amp = 0.5f;
    float freq = 1.0f;
    for (int oct = 0; oct < 4; ++oct) {
        val += amp * smooth_noise2d(x * freq, y * freq, seed + (uint32_t)oct * 97U);
        freq *= 2.02f;
        amp *= 0.5f;
    }
    return clamp_f32(val, 0.0f, 1.0f);
}

eid_world_config_t eid_world_config_default(void) {
    eid_world_config_t cfg;
    cfg.width = 512.0f;
    cfg.height = 512.0f;
    cfg.grid_width = 64U;
    cfg.grid_height = 64U;
    cfg.boundary_mode = EID_BOUNDARY_TOROIDAL;
    cfg.diffusion_coeff = 2.0f;
    cfg.regeneration_rate = 0.14f;
    cfg.max_cell_nutrient = 25.0f;
    cfg.initial_density = 0.55f;
    cfg.temperature_base = 20.0f;
    cfg.cluster_count = 14U;
    cfg.toxicity_diffusion = 1.2f;
    cfg.toxicity_decay = 0.025f;
    cfg.pheromone_diffusion = 3.5f;
    cfg.pheromone_decay = 0.18f;
    cfg.seasonal_amplitude = 6.5f;
    cfg.season_period_sec = 240.0f;
    cfg.day_period_sec = 40.0f;
    cfg.carrion_decay_rate = 0.06f;
    return cfg;
}

static void populate_world_fields(eid_world_t* world, eid_rng_t* rng) {
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    float max_n = world->config.max_cell_nutrient;
    float base_n = max_n * clamp_f32(world->config.initial_density, 0.0f, 1.0f);
    uint32_t terrain_seed = rng ? eid_rng_next_u32(rng) : 1337U;

    world->current_light = 0.85f;
    world->seasonal_temp_offset = 0.0f;
    world->season_phase = 0.0f;
    world->day_phase = 0.25f;
    world->oxygen = 0.21f;
    world->co2 = 0.04f;
    world->rainfall = 1.0f;
    world->epoch_temp_offset = 0.0f;
    world->sea_level = 0.30f;
    world->volcanic_activity = 0.0f;
    world->epoch_index = 0U;
    world->storm_x = world->config.width * 0.25f;
    world->storm_y = world->config.height * 0.50f;
    world->storm_radius =
        (world->config.width < world->config.height ? world->config.width : world->config.height) *
        0.16f;

    for (uint32_t y = 0; y < gh; ++y) {
        float ny = (gh > 1U) ? ((float)y / (float)gh) : 0.5f;
        /* Equator-to-pole latitude gradient (warm center, cool poles). */
        float lat_temp = (1.0f - 2.0f * fabsf(ny - 0.5f)) * 22.0f - 11.0f;
        for (uint32_t x = 0; x < gw; ++x) {
            float nx = (gw > 1U) ? ((float)x / (float)gw) : 0.5f;
            uint32_t idx = y * gw + x;
            float elev = fbm2d(nx * 4.5f, ny * 4.5f, terrain_seed);
            float moist = fbm2d(nx * 3.5f + 11.3f, ny * 3.5f + 7.1f, terrain_seed ^ 0x5A5AU);

            world->elevation[idx] = elev;
            world->moisture[idx] = moist;
            /* Higher altitude is cooler; lower valleys/water are warmer. */
            world->temperature[idx] =
                world->config.temperature_base + lat_temp - (elev - 0.5f) * 14.0f;
            float noise = rng ? eid_rng_range_f32(rng, 0.4f, 1.1f) : 1.0f;
            float fertility = 0.35f + 0.65f * moist;
            world->nutrients[idx] =
                (elev >= 0.26f) ? clamp_f32(base_n * 0.5f * fertility * noise, 0.0f, max_n) : 0.0f;
            world->plankton[idx] =
                (elev < 0.34f) ? clamp_f32(base_n * 0.65f * noise, 0.0f, max_n) : 0.0f;
            world->toxicity[idx] = 0.0f;
            world->pheromone[idx] = 0.0f;
            world->alarm_pheromone[idx] = 0.0f;
            world->carrion[idx] = 0.0f;
            world->microbes[idx] =
                (elev >= 0.26f) ? clamp_f32(0.15f + 0.35f * moist, 0.05f, 0.65f) : 0.05f;
            world->shrubs[idx] =
                (elev >= 0.28f) ? clamp_f32(base_n * 0.25f * (0.4f + 0.6f * moist), 0.0f, max_n)
                                : 0.0f;
            world->fruits[idx] =
                (elev >= 0.28f) ? clamp_f32(base_n * 0.10f * moist, 0.0f, max_n * 0.5f) : 0.0f;
        }
    }
    eid_world_compute_flow(world);

    if (rng && world->config.cluster_count > 0U) {
        for (uint32_t c = 0; c < world->config.cluster_count; ++c) {
            float cx = eid_rng_range_f32(rng, 0.0f, world->config.width);
            float cy = eid_rng_range_f32(rng, 0.0f, world->config.height);
            float radius =
                eid_rng_range_f32(rng, world->cell_width * 2.5f, world->cell_width * 8.0f);
            float inv_two_sigma2 = 1.0f / (2.0f * radius * radius);
            float peak = max_n * eid_rng_range_f32(rng, 0.4f, 0.9f);

            for (uint32_t y = 0; y < gh; ++y) {
                float py = ((float)y + 0.5f) * world->cell_height;
                for (uint32_t x = 0; x < gw; ++x) {
                    float px = ((float)x + 0.5f) * world->cell_width;
                    eid_vec2_t d =
                        eid_world_delta(world, eid_vec2_make(cx, cy), eid_vec2_make(px, py));
                    float dist2 = d.x * d.x + d.y * d.y;
                    float bump = peak * expf(-dist2 * inv_two_sigma2);
                    uint32_t idx = y * gw + x;
                    world->nutrients[idx] = clamp_f32(world->nutrients[idx] + bump, 0.0f, max_n);
                }
            }
        }

        for (uint32_t t = 0; t < 2U; ++t) {
            float tx = eid_rng_range_f32(rng, 0.0f, world->config.width);
            float ty = eid_rng_range_f32(rng, 0.0f, world->config.height);
            eid_world_paint_toxicity(world, tx, ty, world->cell_width * 4.5f, 0.45f);
        }
    }

    (void)eid_world_recompute_total_nutrients(world);
}

eid_status_t eid_world_init(eid_world_t* world, const eid_world_config_t* config, eid_rng_t* rng) {
    if (!world || !config)
        return EID_ERR_INVALID_ARG;
    if (config->width <= 0.0f || config->height <= 0.0f || config->grid_width == 0U ||
        config->grid_height == 0U || config->max_cell_nutrient < 0.0f ||
        config->diffusion_coeff < 0.0f || config->regeneration_rate < 0.0f) {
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
    world->toxicity = (float*)calloc(world->cell_count, sizeof(float));
    world->pheromone = (float*)calloc(world->cell_count, sizeof(float));
    world->carrion = (float*)calloc(world->cell_count, sizeof(float));
    world->plankton = (float*)calloc(world->cell_count, sizeof(float));
    world->alarm_pheromone = (float*)calloc(world->cell_count, sizeof(float));
    world->elevation = (float*)calloc(world->cell_count, sizeof(float));
    world->moisture = (float*)calloc(world->cell_count, sizeof(float));
    world->microbes = (float*)calloc(world->cell_count, sizeof(float));
    world->flow_x = (float*)calloc(world->cell_count, sizeof(float));
    world->flow_y = (float*)calloc(world->cell_count, sizeof(float));
    world->shrubs = (float*)calloc(world->cell_count, sizeof(float));
    world->fruits = (float*)calloc(world->cell_count, sizeof(float));
    if (!world->nutrients || !world->nutrients_scratch || !world->temperature || !world->toxicity ||
        !world->pheromone || !world->carrion || !world->plankton || !world->alarm_pheromone ||
        !world->elevation || !world->moisture || !world->microbes || !world->flow_x ||
        !world->flow_y || !world->shrubs || !world->fruits) {
        eid_world_destroy(world);
        return EID_ERR_OUT_OF_MEMORY;
    }

    populate_world_fields(world, rng);
    return EID_OK;
}

void eid_world_destroy(eid_world_t* world) {
    if (!world)
        return;
    free(world->nutrients);
    free(world->nutrients_scratch);
    free(world->temperature);
    free(world->toxicity);
    free(world->pheromone);
    free(world->carrion);
    free(world->plankton);
    free(world->alarm_pheromone);
    free(world->elevation);
    free(world->moisture);
    free(world->microbes);
    free(world->flow_x);
    free(world->flow_y);
    free(world->shrubs);
    free(world->fruits);
    memset(world, 0, sizeof(*world));
}

void eid_world_reset(eid_world_t* world, eid_rng_t* rng) {
    if (!world || !world->nutrients)
        return;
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
            if (vel)
                vel->x = fabsf(vel->x);
        } else if (pos->x >= w) {
            pos->x = w - (pos->x - w) - 1e-4f;
            if (vel)
                vel->x = -fabsf(vel->x);
        }
        if (pos->y < 0.0f) {
            pos->y = -pos->y;
            if (vel)
                vel->y = fabsf(vel->y);
        } else if (pos->y >= h) {
            pos->y = h - (pos->y - h) - 1e-4f;
            if (vel)
                vel->y = -fabsf(vel->y);
        }
        pos->x = clamp_f32(pos->x, 0.0f, w - 1e-4f);
        pos->y = clamp_f32(pos->y, 0.0f, h - 1e-4f);
        break;

    case EID_BOUNDARY_BOUNDED:
    default:
        if (pos->x < 0.0f) {
            pos->x = 0.0f;
            if (vel && vel->x < 0.0f)
                vel->x = 0.0f;
        } else if (pos->x >= w) {
            pos->x = w - 1e-4f;
            if (vel && vel->x > 0.0f)
                vel->x = 0.0f;
        }
        if (pos->y < 0.0f) {
            pos->y = 0.0f;
            if (vel && vel->y < 0.0f)
                vel->y = 0.0f;
        } else if (pos->y >= h) {
            pos->y = h - 1e-4f;
            if (vel && vel->y > 0.0f)
                vel->y = 0.0f;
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
        if (dx > half_w)
            dx -= world->config.width;
        else if (dx < -half_w)
            dx += world->config.width;
        if (dy > half_h)
            dy -= world->config.height;
        else if (dy < -half_h)
            dy += world->config.height;
    }
    return eid_vec2_make(dx, dy);
}

static uint32_t cell_index_coords(const eid_world_t* world, int32_t gx, int32_t gy) {
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    uint32_t wx, wy;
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

static eid_vec2_t sample_field_gradient(const eid_world_t* world, const float* field, float x,
                                        float y) {
    int32_t gx = (int32_t)floorf(x / world->cell_width);
    int32_t gy = (int32_t)floorf(y / world->cell_height);
    float r = field[cell_index_coords(world, gx + 1, gy)];
    float l = field[cell_index_coords(world, gx - 1, gy)];
    float u = field[cell_index_coords(world, gx, gy + 1)];
    float d = field[cell_index_coords(world, gx, gy - 1)];
    return eid_vec2_make((r - l) / (2.0f * world->cell_width),
                         (u - d) / (2.0f * world->cell_height));
}

float eid_world_sample_nutrient(const eid_world_t* world, float x, float y) {
    return world->nutrients[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_nutrient_gradient(const eid_world_t* world, float x, float y) {
    return sample_field_gradient(world, world->nutrients, x, y);
}

float eid_world_sample_temperature(const eid_world_t* world, float x, float y) {
    return world->temperature[eid_world_cell_index(world, x, y)] + world->seasonal_temp_offset +
           world->epoch_temp_offset;
}

float eid_world_sample_toxicity(const eid_world_t* world, float x, float y) {
    return world->toxicity[eid_world_cell_index(world, x, y)];
}

float eid_world_sample_pheromone(const eid_world_t* world, float x, float y) {
    return world->pheromone[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_pheromone_gradient(const eid_world_t* world, float x, float y) {
    return sample_field_gradient(world, world->pheromone, x, y);
}

float eid_world_sample_carrion(const eid_world_t* world, float x, float y) {
    return world->carrion[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_carrion_gradient(const eid_world_t* world, float x, float y) {
    return sample_field_gradient(world, world->carrion, x, y);
}

float eid_world_sample_elevation(const eid_world_t* world, float x, float y) {
    return world->elevation[eid_world_cell_index(world, x, y)];
}

float eid_world_sample_plankton(const eid_world_t* world, float x, float y) {
    return world->plankton[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_plankton_gradient(const eid_world_t* world, float x, float y) {
    return sample_field_gradient(world, world->plankton, x, y);
}

float eid_world_sample_alarm(const eid_world_t* world, float x, float y) {
    return world->alarm_pheromone[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_alarm_gradient(const eid_world_t* world, float x, float y) {
    return sample_field_gradient(world, world->alarm_pheromone, x, y);
}

bool eid_world_is_water(const eid_world_t* world, float x, float y) {
    return eid_world_sample_elevation(world, x, y) < world->sea_level;
}

bool eid_world_is_mountain(const eid_world_t* world, float x, float y) {
    return eid_world_sample_elevation(world, x, y) > 0.80f;
}

float eid_world_consume_plankton(eid_world_t* world, float x, float y, float requested) {
    if (requested <= 0.0f)
        return 0.0f;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float available = world->plankton[idx];
    float taken = (requested < available) ? requested : available;
    if (taken < 0.0f)
        taken = 0.0f;
    world->plankton[idx] = available - taken;
    if (world->plankton[idx] < 0.0f)
        world->plankton[idx] = 0.0f;
    world->total_plankton -= (double)taken;
    if (world->total_plankton < 0.0)
        world->total_plankton = 0.0;
    return taken;
}

void eid_world_deposit_alarm(eid_world_t* world, float x, float y, float amount) {
    if (amount <= 0.0f)
        return;
    uint32_t idx = eid_world_cell_index(world, x, y);
    world->alarm_pheromone[idx] = clamp_f32(world->alarm_pheromone[idx] + amount, 0.0f, 1.0f);
}

float eid_world_consume_nutrient(eid_world_t* world, float x, float y, float requested) {
    if (requested <= 0.0f)
        return 0.0f;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float available = world->nutrients[idx];
    float taken = (requested < available) ? requested : available;
    if (taken < 0.0f)
        taken = 0.0f;
    world->nutrients[idx] = available - taken;
    if (world->nutrients[idx] < 0.0f)
        world->nutrients[idx] = 0.0f;
    world->total_nutrients -= (double)taken;
    if (world->total_nutrients < 0.0)
        world->total_nutrients = 0.0;
    return taken;
}

float eid_world_consume_carrion(eid_world_t* world, float x, float y, float requested) {
    if (requested <= 0.0f)
        return 0.0f;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float available = world->carrion[idx];
    float taken = (requested < available) ? requested : available;
    if (taken < 0.0f)
        taken = 0.0f;
    world->carrion[idx] = available - taken;
    if (world->carrion[idx] < 0.0f)
        world->carrion[idx] = 0.0f;
    world->total_carrion -= (double)taken;
    if (world->total_carrion < 0.0)
        world->total_carrion = 0.0;
    return taken;
}

void eid_world_deposit_nutrient(eid_world_t* world, float x, float y, float amount) {
    if (amount <= 0.0f)
        return;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float prev = world->nutrients[idx];
    float next = clamp_f32(prev + amount, 0.0f, world->config.max_cell_nutrient);
    world->nutrients[idx] = next;
    world->total_nutrients += (double)(next - prev);
}

void eid_world_deposit_carrion(eid_world_t* world, float x, float y, float amount) {
    if (amount <= 0.0f)
        return;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float prev = world->carrion[idx];
    float next = clamp_f32(prev + amount, 0.0f, world->config.max_cell_nutrient);
    world->carrion[idx] = next;
    world->total_carrion += (double)(next - prev);
}

void eid_world_deposit_toxicity(eid_world_t* world, float x, float y, float amount) {
    if (amount <= 0.0f)
        return;
    uint32_t idx = eid_world_cell_index(world, x, y);
    world->toxicity[idx] = clamp_f32(world->toxicity[idx] + amount, 0.0f, 1.0f);
}

float eid_world_sample_shrubs(const eid_world_t* world, float x, float y) {
    if (!world || !world->shrubs)
        return 0.0f;
    return world->shrubs[eid_world_cell_index(world, x, y)];
}

float eid_world_sample_fruits(const eid_world_t* world, float x, float y) {
    if (!world || !world->fruits)
        return 0.0f;
    return world->fruits[eid_world_cell_index(world, x, y)];
}

float eid_world_consume_shrubs(eid_world_t* world, float x, float y, float requested) {
    if (!world || !world->shrubs || requested <= 0.0f)
        return 0.0f;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float available = world->shrubs[idx];
    float taken = (requested < available) ? requested : available;
    if (taken < 0.0f)
        taken = 0.0f;
    world->shrubs[idx] = available - taken;
    return taken;
}

float eid_world_consume_fruits(eid_world_t* world, float x, float y, float requested) {
    if (!world || !world->fruits || requested <= 0.0f)
        return 0.0f;
    uint32_t idx = eid_world_cell_index(world, x, y);
    float available = world->fruits[idx];
    float taken = (requested < available) ? requested : available;
    if (taken < 0.0f)
        taken = 0.0f;
    world->fruits[idx] = available - taken;
    return taken;
}

void eid_world_deposit_seed(eid_world_t* world, float x, float y, float amount) {
    if (!world || !world->shrubs || amount <= 0.0f)
        return;
    uint32_t idx = eid_world_cell_index(world, x, y);
    if (world->elevation[idx] < world->sea_level - 0.02f)
        return;
    world->shrubs[idx] =
        clamp_f32(world->shrubs[idx] + amount, 0.0f, world->config.max_cell_nutrient);
    world->nutrients[idx] =
        clamp_f32(world->nutrients[idx] + amount * 0.25f, 0.0f, world->config.max_cell_nutrient);
}

void eid_world_deposit_pheromone(eid_world_t* world, float x, float y, float amount) {
    if (amount <= 0.0f)
        return;
    uint32_t idx = eid_world_cell_index(world, x, y);
    world->pheromone[idx] = clamp_f32(world->pheromone[idx] + amount, 0.0f, 1.0f);
}

static void paint_radial(eid_world_t* world, float* field, float max_val, float x, float y,
                         float radius, float amount) {
    if (radius <= 0.0f || amount <= 0.0f)
        return;
    float inv_two_r2 = 1.0f / (2.0f * radius * radius);
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    eid_vec2_t center = eid_vec2_make(x, y);
    for (uint32_t gy = 0; gy < gh; ++gy) {
        float py = ((float)gy + 0.5f) * world->cell_height;
        for (uint32_t gx = 0; gx < gw; ++gx) {
            float px = ((float)gx + 0.5f) * world->cell_width;
            eid_vec2_t d = eid_world_delta(world, center, eid_vec2_make(px, py));
            float d2 = d.x * d.x + d.y * d.y;
            if (d2 <= radius * radius * 2.25f) {
                uint32_t idx = gy * gw + gx;
                float add = amount * expf(-d2 * inv_two_r2);
                field[idx] = clamp_f32(field[idx] + add, 0.0f, max_val);
            }
        }
    }
}

void eid_world_paint_nutrient(eid_world_t* world, float x, float y, float radius, float amount) {
    paint_radial(world, world->nutrients, world->config.max_cell_nutrient, x, y, radius, amount);
    (void)eid_world_recompute_total_nutrients(world);
}

void eid_world_paint_toxicity(eid_world_t* world, float x, float y, float radius, float amount) {
    paint_radial(world, world->toxicity, 1.0f, x, y, radius, amount);
}

void eid_world_update_climate(eid_world_t* world, double elapsed_time) {
    float season_p =
        (world->config.season_period_sec > 1.0f) ? world->config.season_period_sec : 240.0f;
    float day_p = (world->config.day_period_sec > 1.0f) ? world->config.day_period_sec : 40.0f;

    world->season_phase = (float)fmod(elapsed_time / (double)season_p, 1.0);
    world->day_phase = (float)fmod(elapsed_time / (double)day_p, 1.0);

    float season_sin = sinf(world->season_phase * EID_WORLD_TWO_PI);
    float day_sin = sinf(world->day_phase * EID_WORLD_TWO_PI);

    world->seasonal_temp_offset = world->config.seasonal_amplitude * season_sin;
    world->rainfall = 1.0f + 0.30f * cosf(world->season_phase * EID_WORLD_TWO_PI);
    float day_light = 0.55f + 0.45f * day_sin;
    float season_light = 0.80f + 0.20f * season_sin;
    world->current_light = clamp_f32(day_light * season_light, 0.15f, 1.0f);

    /* Moving weather front / rainstorm drifts across the biosphere */
    float w = world->config.width;
    float h = world->config.height;
    world->storm_x = wrap_f32((float)fmod(elapsed_time * 7.5 + (double)w * 0.25, (double)w), w);
    world->storm_y = wrap_f32(h * 0.5f + h * 0.32f * sinf((float)(elapsed_time * 0.045)), h);
    world->storm_radius = (w < h ? w : h) * (0.14f + 0.04f * cosf((float)(elapsed_time * 0.07)));

    /* Long-term geological epochs (glacial/interglacial temperature & sea-level shifts) + volcanism
     */
    float epoch_phase = (float)fmod(elapsed_time / 1800.0, 1.0);
    float epoch_sin = sinf(epoch_phase * EID_WORLD_TWO_PI);
    world->epoch_temp_offset = 4.5f * epoch_sin;
    world->sea_level = clamp_f32(0.30f + 0.055f * epoch_sin, 0.23f, 0.36f);
    world->epoch_index = (uint32_t)(elapsed_time / 900.0);

    double volc_mod = fmod(elapsed_time, 450.0);
    if (elapsed_time > 60.0 && volc_mod < 15.0) {
        world->volcanic_activity =
            clamp_f32(sinf((float)(volc_mod / 15.0) * 3.14159265f), 0.0f, 1.0f);
    } else {
        world->volcanic_activity = 0.0f;
    }
}

void eid_world_compute_flow(eid_world_t* world) {
    if (!world || !world->elevation || !world->flow_x || !world->flow_y)
        return;
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    bool toroidal = (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL);
    for (uint32_t y = 0; y < gh; ++y) {
        uint32_t y_up = toroidal ? ((y + 1U == gh) ? 0U : y + 1U) : ((y + 1U == gh) ? y : y + 1U);
        uint32_t y_dn = toroidal ? ((y == 0U) ? gh - 1U : y - 1U) : ((y == 0U) ? 0U : y - 1U);
        for (uint32_t x = 0; x < gw; ++x) {
            uint32_t x_rt =
                toroidal ? ((x + 1U == gw) ? 0U : x + 1U) : ((x + 1U == gw) ? x : x + 1U);
            uint32_t x_lt = toroidal ? ((x == 0U) ? gw - 1U : x - 1U) : ((x == 0U) ? 0U : x - 1U);
            uint32_t idx = y * gw + x;
            float gx = (world->elevation[y * gw + x_rt] - world->elevation[y * gw + x_lt]) * 0.5f;
            float gy = (world->elevation[y_up * gw + x] - world->elevation[y_dn * gw + x]) * 0.5f;
            /* Downhill slope + gentle planetary Coriolis swirl */
            float fx = -gx * 10.0f + 0.12f;
            float fy = -gy * 10.0f + 0.04f * sinf((float)x * 0.25f);
            float mag = sqrtf(fx * fx + fy * fy);
            if (mag > 1.0f) {
                fx /= mag;
                fy /= mag;
            }
            world->flow_x[idx] = fx;
            world->flow_y[idx] = fy;
        }
    }
}

float eid_world_sample_microbes(const eid_world_t* world, float x, float y) {
    if (!world || !world->microbes)
        return 0.0f;
    return world->microbes[eid_world_cell_index(world, x, y)];
}

eid_vec2_t eid_world_sample_flow(const eid_world_t* world, float x, float y) {
    if (!world || !world->flow_x || !world->flow_y)
        return eid_vec2_make(0.0f, 0.0f);
    uint32_t idx = eid_world_cell_index(world, x, y);
    return eid_vec2_make(world->flow_x[idx], world->flow_y[idx]);
}

static uint32_t diffuse_field_in_place(eid_world_t* world, float** field_ptr, float coeff,
                                       float decay, float max_val, float dt) {
    if (dt <= 0.0f || (coeff <= 0.0f && decay <= 0.0f))
        return 0U;

    float dx = (world->cell_width < world->cell_height) ? world->cell_width : world->cell_height;
    float dx2 = dx * dx;
    float raw_lambda = (coeff * dt) / dx2;

    const float safe_lambda = 0.20f;
    uint32_t substeps = 1U;
    if (raw_lambda > safe_lambda)
        substeps = (uint32_t)ceilf(raw_lambda / safe_lambda);
    if (substeps > 64U)
        substeps = 64U;

    float lambda = raw_lambda / (float)substeps;
    if (lambda > 0.249f)
        lambda = 0.249f;
    float decay_mul = (decay > 0.0f) ? expf(-decay * (dt / (float)substeps)) : 1.0f;

    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    bool toroidal = (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL);

    for (uint32_t step = 0; step < substeps; ++step) {
        const float* src = *field_ptr;
        float* dst = world->nutrients_scratch;

        for (uint32_t y = 0; y < gh; ++y) {
            uint32_t y_up =
                toroidal ? ((y + 1U == gh) ? 0U : y + 1U) : ((y + 1U == gh) ? y : y + 1U);
            uint32_t y_dn = toroidal ? ((y == 0U) ? gh - 1U : y - 1U) : ((y == 0U) ? 0U : y - 1U);
            for (uint32_t x = 0; x < gw; ++x) {
                uint32_t x_rt =
                    toroidal ? ((x + 1U == gw) ? 0U : x + 1U) : ((x + 1U == gw) ? x : x + 1U);
                uint32_t x_lt =
                    toroidal ? ((x == 0U) ? gw - 1U : x - 1U) : ((x == 0U) ? 0U : x - 1U);

                float center = src[y * gw + x];
                float laplacian = src[y * gw + x_rt] + src[y * gw + x_lt] + src[y_up * gw + x] +
                                  src[y_dn * gw + x] - 4.0f * center;

                float updated = (center + lambda * laplacian) * decay_mul;
                dst[y * gw + x] = clamp_f32(updated, 0.0f, max_val);
            }
        }

        float* tmp = *field_ptr;
        *field_ptr = world->nutrients_scratch;
        world->nutrients_scratch = tmp;
    }
    return substeps;
}

void eid_world_diffuse_nutrients(eid_world_t* world, float dt) {
    world->last_substeps =
        diffuse_field_in_place(world, &world->nutrients, world->config.diffusion_coeff, 0.0f,
                               world->config.max_cell_nutrient, dt);
}

void eid_world_update_secondary_fields(eid_world_t* world, float dt) {
    (void)diffuse_field_in_place(world, &world->toxicity, world->config.toxicity_diffusion,
                                 world->config.toxicity_decay, 1.0f, dt);
    (void)diffuse_field_in_place(world, &world->pheromone, world->config.pheromone_diffusion,
                                 world->config.pheromone_decay, 1.0f, dt);
    (void)diffuse_field_in_place(world, &world->alarm_pheromone, 4.5f, 0.45f, 1.0f, dt);
    (void)diffuse_field_in_place(world, &world->plankton, 1.4f, 0.0f,
                                 world->config.max_cell_nutrient, dt);
    (void)diffuse_field_in_place(world, &world->microbes, 0.35f, 0.02f, 1.0f, dt);

    /* Advect aquatic plankton along downhill river/basin currents */
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    bool toroidal = (world->config.boundary_mode == EID_BOUNDARY_TOROIDAL);
    float max_n = world->config.max_cell_nutrient;
    if (dt > 0.0f && world->flow_x && world->flow_y) {
        for (uint32_t y = 0; y < gh; ++y) {
            uint32_t y_up =
                toroidal ? ((y + 1U == gh) ? 0U : y + 1U) : ((y + 1U == gh) ? y : y + 1U);
            uint32_t y_dn = toroidal ? ((y == 0U) ? gh - 1U : y - 1U) : ((y == 0U) ? 0U : y - 1U);
            for (uint32_t x = 0; x < gw; ++x) {
                uint32_t x_rt =
                    toroidal ? ((x + 1U == gw) ? 0U : x + 1U) : ((x + 1U == gw) ? x : x + 1U);
                uint32_t x_lt =
                    toroidal ? ((x == 0U) ? gw - 1U : x - 1U) : ((x == 0U) ? 0U : x - 1U);
                uint32_t idx = y * gw + x;
                float p_c = world->plankton[idx];
                float fx = world->flow_x[idx];
                float fy = world->flow_y[idx];
                float p_x =
                    (fx >= 0.0f) ? world->plankton[y * gw + x_lt] : world->plankton[y * gw + x_rt];
                float p_y =
                    (fy >= 0.0f) ? world->plankton[y_dn * gw + x] : world->plankton[y_up * gw + x];
                float adv = (fabsf(fx) * (p_x - p_c) + fabsf(fy) * (p_y - p_c)) * 0.25f * dt;
                world->nutrients_scratch[idx] = clamp_f32(p_c + adv, 0.0f, max_n);
            }
        }
        memcpy(world->plankton, world->nutrients_scratch, sizeof(float) * world->cell_count);
    }

    /* Soil microbes bloom on carrion, suffer from toxicity, and accelerate carrion mineralization
     */
    float decay_r = world->config.carrion_decay_rate;
    double carrion_sum = 0.0;
    for (uint32_t i = 0; i < world->cell_count; ++i) {
        float m = world->microbes[i];
        float c = world->carrion[i];
        float tox = world->toxicity[i];
        float dm = (0.04f * (0.25f + world->moisture[i]) +
                    0.14f * (c / (max_n > 0.0f ? max_n : 1.0f)) - 0.35f * tox) *
                   dt;
        m = clamp_f32(m + dm * (1.0f - m * 0.5f), 0.02f, 1.0f);
        world->microbes[i] = m;

        if (c > 1e-5f) {
            float eff_rate = decay_r * (0.45f + 1.45f * m);
            float mineralized = c * (1.0f - expf(-eff_rate * dt));
            world->carrion[i] = c - mineralized;
            world->nutrients[i] = clamp_f32(world->nutrients[i] + mineralized * 0.85f, 0.0f, max_n);
            carrion_sum += (double)world->carrion[i];
        }
    }
    world->total_carrion = carrion_sum;

    /* Periodic volcanic eruptions release localized toxicity, mineral ash nutrients, and CO2 */
    if (world->volcanic_activity > 0.10f && dt > 0.0f) {
        uint32_t vent_idx = (world->epoch_index * 97U + 131U) % world->cell_count;
        float vx = ((float)(vent_idx % gw) + 0.5f) * world->cell_width;
        float vy = ((float)(vent_idx / gw) + 0.5f) * world->cell_height;
        paint_radial(world, world->toxicity, 1.0f, vx, vy, world->cell_width * 3.5f,
                     0.18f * world->volcanic_activity * dt);
        paint_radial(world, world->nutrients, max_n, vx, vy, world->cell_width * 5.0f,
                     0.65f * world->volcanic_activity * dt);
        world->co2 = clamp_f32(world->co2 + 0.0008f * world->volcanic_activity * dt, 0.02f, 0.08f);
    }
}

void eid_world_regenerate_nutrients(eid_world_t* world, float dt) {
    if (dt <= 0.0f || world->config.regeneration_rate <= 0.0f)
        return;
    float max_n = world->config.max_cell_nutrient;
    float co2_boost = clamp_f32(world->co2 / 0.04f, 0.5f, 1.8f);
    float r = world->config.regeneration_rate * world->current_light * co2_boost;
    double sum = 0.0;
    double psum = 0.0;
    uint32_t gw = world->config.grid_width;
    uint32_t gh = world->config.grid_height;
    float storm_r2 = world->storm_radius * world->storm_radius;
    eid_vec2_t storm_center = eid_vec2_make(world->storm_x, world->storm_y);

    for (uint32_t y = 0; y < gh; ++y) {
        float py = ((float)y + 0.5f) * world->cell_height;
        for (uint32_t x = 0; x < gw; ++x) {
            float px = ((float)x + 0.5f) * world->cell_width;
            uint32_t i = y * gw + x;
            float elev = world->elevation[i];
            eid_vec2_t ds = eid_world_delta(world, storm_center, eid_vec2_make(px, py));
            float storm_boost =
                (storm_r2 > 1.0f && (ds.x * ds.x + ds.y * ds.y) < storm_r2) ? 1.55f : 1.0f;

            /* Terrestrial flora on land: fast grass/nutrients + hardy shrubs + seasonal fruits */
            if (elev >= world->sea_level - 0.04f) {
                float n = world->nutrients[i];
                float fertility =
                    (0.40f + 0.85f * world->moisture[i]) * world->rainfall * storm_boost;
                float headroom = (max_n > 0.0f) ? (1.0f - n / max_n) : 0.0f;
                float growth = r * fertility * headroom * (n + 0.30f) * dt;
                world->nutrients[i] = clamp_f32(n + growth, 0.0f, max_n);

                if (elev >= world->sea_level - 0.02f) {
                    float sh = world->shrubs[i];
                    float sh_headroom = (max_n > 0.0f) ? (1.0f - sh / max_n) : 0.0f;
                    float sh_growth = r * 0.38f * (0.55f + 0.45f * world->moisture[i]) *
                                      sh_headroom * (sh + 0.15f) * dt;
                    world->shrubs[i] = clamp_f32(sh + sh_growth, 0.0f, max_n);

                    float max_fr = max_n * 0.5f;
                    float fr = world->fruits[i];
                    float fr_cap = clamp_f32(sh * 0.55f, 0.0f, max_fr);
                    if (fr < fr_cap) {
                        float fr_growth = r * 0.45f * world->moisture[i] * storm_boost *
                                          (1.0f - fr / (max_fr > 0.0f ? max_fr : 1.0f)) *
                                          (sh * 0.25f) * dt;
                        world->fruits[i] = clamp_f32(fr + fr_growth, 0.0f, fr_cap);
                    } else {
                        world->fruits[i] *= expf(-0.04f * dt);
                    }
                }
            } else {
                world->nutrients[i] *= expf(-0.08f * dt);
                world->shrubs[i] *= expf(-0.08f * dt);
                world->fruits[i] *= expf(-0.12f * dt);
            }
            sum += (double)world->nutrients[i];

            /* Aquatic phytoplankton in water basins */
            if (elev < world->sea_level + 0.04f) {
                float p = world->plankton[i];
                float headroom = (max_n > 0.0f) ? (1.0f - p / max_n) : 0.0f;
                float pgrowth = r * 1.15f * headroom * (p + 0.35f) * dt;
                world->plankton[i] = clamp_f32(p + pgrowth, 0.0f, max_n);
            } else {
                world->plankton[i] *= expf(-0.15f * dt);
            }
            psum += (double)world->plankton[i];
        }
    }
    world->total_nutrients = sum;
    world->total_plankton = psum;
}

typedef struct regen_row_ctx {
    eid_world_t* world;
    float dt;
    float r;
    float max_n;
    float storm_r2;
    eid_vec2_t storm_center;
    double row_nut[512];
    double row_plk[512];
} regen_row_ctx_t;

static void regen_rows_range(uint32_t y_start, uint32_t y_end, void* user_data) {
    regen_row_ctx_t* ctx = (regen_row_ctx_t*)user_data;
    eid_world_t* world = ctx->world;
    float dt = ctx->dt;
    float r = ctx->r;
    float max_n = ctx->max_n;
    uint32_t gw = world->config.grid_width;

    for (uint32_t y = y_start; y < y_end; ++y) {
        double r_sum = 0.0;
        double r_psum = 0.0;
        float py = ((float)y + 0.5f) * world->cell_height;
        for (uint32_t x = 0; x < gw; ++x) {
            float px = ((float)x + 0.5f) * world->cell_width;
            uint32_t i = y * gw + x;
            float elev = world->elevation[i];
            eid_vec2_t ds = eid_world_delta(world, ctx->storm_center, eid_vec2_make(px, py));
            float storm_boost =
                (ctx->storm_r2 > 1.0f && (ds.x * ds.x + ds.y * ds.y) < ctx->storm_r2) ? 1.55f
                                                                                      : 1.0f;

            if (elev >= world->sea_level - 0.04f) {
                float n = world->nutrients[i];
                float fertility =
                    (0.40f + 0.85f * world->moisture[i]) * world->rainfall * storm_boost;
                float headroom = (max_n > 0.0f) ? (1.0f - n / max_n) : 0.0f;
                float growth = r * fertility * headroom * (n + 0.30f) * dt;
                world->nutrients[i] = clamp_f32(n + growth, 0.0f, max_n);

                if (elev >= world->sea_level - 0.02f) {
                    float sh = world->shrubs[i];
                    float sh_headroom = (max_n > 0.0f) ? (1.0f - sh / max_n) : 0.0f;
                    float sh_growth = r * 0.38f * (0.55f + 0.45f * world->moisture[i]) *
                                      sh_headroom * (sh + 0.15f) * dt;
                    world->shrubs[i] = clamp_f32(sh + sh_growth, 0.0f, max_n);

                    float max_fr = max_n * 0.5f;
                    float fr = world->fruits[i];
                    float fr_cap = clamp_f32(sh * 0.55f, 0.0f, max_fr);
                    if (fr < fr_cap) {
                        float fr_growth = r * 0.45f * world->moisture[i] * storm_boost *
                                          (1.0f - fr / (max_fr > 0.0f ? max_fr : 1.0f)) *
                                          (sh * 0.25f) * dt;
                        world->fruits[i] = clamp_f32(fr + fr_growth, 0.0f, fr_cap);
                    } else {
                        world->fruits[i] *= expf(-0.04f * dt);
                    }
                }
            } else {
                world->nutrients[i] *= expf(-0.08f * dt);
                world->shrubs[i] *= expf(-0.08f * dt);
                world->fruits[i] *= expf(-0.12f * dt);
            }
            r_sum += (double)world->nutrients[i];

            if (elev < world->sea_level + 0.04f) {
                float p = world->plankton[i];
                float headroom = (max_n > 0.0f) ? (1.0f - p / max_n) : 0.0f;
                float pgrowth = r * 1.15f * headroom * (p + 0.35f) * dt;
                world->plankton[i] = clamp_f32(p + pgrowth, 0.0f, max_n);
            } else {
                world->plankton[i] *= expf(-0.15f * dt);
            }
            r_psum += (double)world->plankton[i];
        }
        ctx->row_nut[y] = r_sum;
        ctx->row_plk[y] = r_psum;
    }
}

void eid_world_regenerate_nutrients_parallel(eid_world_t* world, float dt,
                                             eid_thread_pool_t* pool) {
    if (!world || dt <= 0.0f || world->config.regeneration_rate <= 0.0f)
        return;
    if (!pool || world->config.grid_height > 512U) {
        eid_world_regenerate_nutrients(world, dt);
        return;
    }
    regen_row_ctx_t ctx;
    ctx.world = world;
    ctx.dt = dt;
    float co2_boost = clamp_f32(world->co2 / 0.04f, 0.5f, 1.8f);
    ctx.r = world->config.regeneration_rate * world->current_light * co2_boost;
    ctx.max_n = world->config.max_cell_nutrient;
    ctx.storm_r2 = world->storm_radius * world->storm_radius;
    ctx.storm_center = eid_vec2_make(world->storm_x, world->storm_y);

    uint32_t gh = world->config.grid_height;
    eid_thread_pool_parallel_for(pool, gh, 8U, regen_rows_range, &ctx);

    double sum = 0.0;
    double psum = 0.0;
    for (uint32_t y = 0; y < gh; ++y) {
        sum += ctx.row_nut[y];
        psum += ctx.row_plk[y];
    }
    world->total_nutrients = sum;
    world->total_plankton = psum;
}

double eid_world_recompute_total_nutrients(eid_world_t* world) {
    double sum = 0.0;
    double csum = 0.0;
    double psum = 0.0;
    for (uint32_t i = 0; i < world->cell_count; ++i) {
        sum += (double)world->nutrients[i];
        csum += (double)world->carrion[i];
        psum += (double)world->plankton[i];
    }
    world->total_nutrients = sum;
    world->total_carrion = csum;
    world->total_plankton = psum;
    return sum;
}

uint64_t eid_world_hash(const eid_world_t* world, uint64_t hash) {
    hash = eid_hash_u32(hash, world->config.grid_width);
    hash = eid_hash_u32(hash, world->config.grid_height);
    for (uint32_t i = 0; i < world->cell_count; ++i) {
        hash = eid_hash_f32(hash, world->nutrients[i]);
        hash = eid_hash_f32(hash, world->toxicity[i]);
        hash = eid_hash_f32(hash, world->pheromone[i]);
        hash = eid_hash_f32(hash, world->carrion[i]);
        hash = eid_hash_f32(hash, world->plankton[i]);
        hash = eid_hash_f32(hash, world->microbes[i]);
        hash = eid_hash_f32(hash, world->shrubs[i]);
        hash = eid_hash_f32(hash, world->fruits[i]);
    }
    hash = eid_hash_f32(hash, world->storm_x);
    hash = eid_hash_f32(hash, world->storm_y);
    hash = eid_hash_f32(hash, world->storm_radius);
    hash = eid_hash_f32(hash, world->epoch_temp_offset);
    hash = eid_hash_f32(hash, world->sea_level);
    hash = eid_hash_f32(hash, world->volcanic_activity);
    hash = eid_hash_u32(hash, world->epoch_index);
    return hash;
}
