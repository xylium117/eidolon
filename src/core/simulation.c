#include "eidolon/core/simulation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/core/hash.h"

#define EID_TWO_PI 6.28318530717958647692f

eid_metabolism_config_t eid_metabolism_config_default(void) {
    eid_metabolism_config_t m;
    m.movement_coeff = 0.0028f;
    m.mass_exponent = 0.75f;
    m.speed_exponent = 2.0f;
    m.sensory_coeff = 0.012f;
    m.consumption_rate = 1.6f;
    m.nutrient_energy_gain = 10.0f;
    m.recycle_fraction = 0.65f;
    m.repro_energy_cost = 0.12f;
    return m;
}

eid_sim_config_t eid_sim_config_default(void) {
    eid_sim_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.seed = 12345ULL;
    cfg.tick_rate_hz = 10.0; /* dt = 0.1s per tick for crisp headless/ecological evolution */
    cfg.initial_population = 120U;
    cfg.max_population = 4096U;
    cfg.initial_energy = 75.0f;
    cfg.mutation_enabled = true;
    cfg.recycling_enabled = true;
    cfg.world = eid_world_config_default();
    cfg.mutation = eid_mutation_params_default();
    cfg.metabolism = eid_metabolism_config_default();
    return cfg;
}

eid_status_t eid_sim_config_validate(const eid_sim_config_t* config) {
    if (!config) {
        return EID_ERR_INVALID_ARG;
    }
    if (config->tick_rate_hz <= 0.0 ||
        config->max_population == 0U ||
        config->initial_population > config->max_population ||
        config->initial_energy <= 0.0f) {
        return EID_ERR_INVALID_ARG;
    }
    if (config->world.width <= 0.0f || config->world.height <= 0.0f ||
        config->world.grid_width == 0U || config->world.grid_height == 0U) {
        return EID_ERR_INVALID_ARG;
    }
    if (config->metabolism.recycle_fraction < 0.0f || config->metabolism.recycle_fraction > 1.0f ||
        config->metabolism.repro_energy_cost < 0.0f || config->metabolism.repro_energy_cost >= 1.0f) {
        return EID_ERR_INVALID_ARG;
    }
    return EID_OK;
}

static void spawn_initial_population(eid_simulation_t* sim) {
    for (uint32_t i = 0; i < sim->config.initial_population; ++i) {
        eid_genome_t g;
        eid_genome_init_random(&g, &sim->rng.init);

        float x = eid_rng_range_f32(&sim->rng.init, 0.0f, sim->world.config.width);
        float y = eid_rng_range_f32(&sim->rng.init, 0.0f, sim->world.config.height);
        float angle = eid_rng_range_f32(&sim->rng.init, 0.0f, EID_TWO_PI);
        float speed = eid_rng_range_f32(&sim->rng.init, 2.0f, g.genes[EID_GENE_MAX_SPEED] * 0.5f);

        eid_spawn_params_t sp;
        sp.parent_id = 0ULL;
        sp.species_id = 1U;
        sp.generation = 0U;
        sp.birth_tick = 0ULL;
        sp.position = eid_vec2_make(x, y);
        sp.velocity = eid_vec2_make(cosf(angle) * speed, sinf(angle) * speed);
        sp.initial_energy = sim->config.initial_energy;
        sp.genome = &g;
        (void)eid_organism_spawn(&sim->organisms, &sp);
    }
}

static void collect_statistics(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    uint32_t alive = 0U;
    double sum_energy = 0.0;
    double sum_gen = 0.0;
    double sum_age = 0.0;
    double sum_speed = 0.0;
    double sum_size = 0.0;
    double sum_eff = 0.0;
    double sum_sense = 0.0;

    double trait_sum[EID_GENE_COUNT] = {0.0};
    double trait_sq_sum[EID_GENE_COUNT] = {0.0};

    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i]) {
            continue;
        }
        alive += 1U;
        sum_energy += (double)org->energy[i];
        sum_gen += (double)org->generation[i];
        sum_age += (double)org->age[i];
        sum_speed += (double)org->genomes[i].genes[EID_GENE_MAX_SPEED];
        sum_size += (double)org->genomes[i].genes[EID_GENE_BODY_SIZE];
        sum_eff += (double)org->genomes[i].genes[EID_GENE_METABOLIC_EFFICIENCY];
        sum_sense += (double)org->genomes[i].genes[EID_GENE_SENSORY_RADIUS];

        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            double nv = (double)eid_genome_normalize_gene((eid_gene_id_t)g, org->genomes[i].genes[g]);
            trait_sum[g] += nv;
            trait_sq_sum[g] += nv * nv;
        }
    }

    sim->stats.tick = sim->timestep.tick;
    sim->stats.population = alive;
    sim->stats.total_organism_energy = sum_energy;
    sim->stats.total_world_nutrients = eid_world_recompute_total_nutrients(&sim->world);

    if (alive > 0U) {
        double inv = 1.0 / (double)alive;
        sim->stats.mean_generation = (float)(sum_gen * inv);
        sim->stats.mean_age = (float)(sum_age * inv);
        sim->stats.mean_speed = (float)(sum_speed * inv);
        sim->stats.mean_body_size = (float)(sum_size * inv);
        sim->stats.mean_efficiency = (float)(sum_eff * inv);
        sim->stats.mean_sensory_radius = (float)(sum_sense * inv);

        double total_var = 0.0;
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            double mean = trait_sum[g] * inv;
            double var = trait_sq_sum[g] * inv - mean * mean;
            if (var < 0.0) {
                var = 0.0;
            }
            total_var += var;
        }
        sim->stats.genetic_variance = (float)(total_var / (double)EID_GENE_COUNT);
    } else {
        sim->stats.mean_generation = 0.0f;
        sim->stats.mean_age = 0.0f;
        sim->stats.mean_speed = 0.0f;
        sim->stats.mean_body_size = 0.0f;
        sim->stats.mean_efficiency = 0.0f;
        sim->stats.mean_sensory_radius = 0.0f;
        sim->stats.genetic_variance = 0.0f;
    }

    sim->stats.state_hash = eid_simulation_state_hash(sim);
}

eid_status_t eid_simulation_init(eid_simulation_t* sim, const eid_sim_config_t* config) {
    eid_status_t st = eid_sim_config_validate(config);
    if (st != EID_OK) {
        return st;
    }
    if (!sim) {
        return EID_ERR_INVALID_ARG;
    }

    memset(sim, 0, sizeof(*sim));
    sim->config = *config;
    eid_rng_streams_init(&sim->rng, sim->config.seed);
    eid_timestep_init(&sim->timestep, sim->config.tick_rate_hz);

    st = eid_world_init(&sim->world, &sim->config.world, &sim->rng.world);
    if (st != EID_OK) {
        return st;
    }

    st = eid_organism_store_init(&sim->organisms, sim->config.max_population);
    if (st != EID_OK) {
        eid_world_destroy(&sim->world);
        return st;
    }

    sim->repro_queue_capacity = sim->config.max_population;
    sim->repro_queue = (uint32_t*)malloc(sim->repro_queue_capacity * sizeof(uint32_t));
    if (!sim->repro_queue) {
        eid_simulation_destroy(sim);
        return EID_ERR_OUT_OF_MEMORY;
    }

    spawn_initial_population(sim);
    collect_statistics(sim);
    return EID_OK;
}

void eid_simulation_destroy(eid_simulation_t* sim) {
    if (!sim) {
        return;
    }
    free(sim->repro_queue);
    eid_organism_store_destroy(&sim->organisms);
    eid_world_destroy(&sim->world);
    memset(sim, 0, sizeof(*sim));
}

void eid_simulation_reset(eid_simulation_t* sim) {
    if (!sim) {
        return;
    }
    eid_rng_streams_init(&sim->rng, sim->config.seed);
    eid_timestep_reset(&sim->timestep);
    eid_world_reset(&sim->world, &sim->rng.world);
    eid_organism_store_reset(&sim->organisms);
    memset(&sim->stats, 0, sizeof(sim->stats));
    sim->paused = false;

    spawn_initial_population(sim);
    collect_statistics(sim);
}

static void phase_sense_and_move(eid_simulation_t* sim, float dt) {
    eid_organism_store_t* org = &sim->organisms;

    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i]) {
            continue;
        }

        float px = org->pos_x[i];
        float py = org->pos_y[i];

        float food = eid_world_sample_nutrient(&sim->world, px, py);
        eid_vec2_t grad = eid_world_nutrient_gradient(&sim->world, px, py);
        org->sensed_food[i] = food;
        org->sensed_grad_x[i] = grad.x;
        org->sensed_grad_y[i] = grad.y;

        float max_speed = org->genomes[i].genes[EID_GENE_MAX_SPEED];
        float max_accel = org->genomes[i].genes[EID_GENE_ACCELERATION];
        float grad_mag = sqrtf(grad.x * grad.x + grad.y * grad.y);

        float dir_x = 0.0f;
        float dir_y = 0.0f;
        if (grad_mag > 1e-4f) {
            org->behaviour[i] = (uint8_t)EID_BEHAV_FORAGE;
            dir_x = grad.x / grad_mag;
            dir_y = grad.y / grad_mag;
        } else {
            org->behaviour[i] = (uint8_t)EID_BEHAV_WANDER;
            float jitter = eid_rng_range_f32(&sim->rng.behaviour, -0.45f, 0.45f);
            float ang = org->orientation[i] + jitter;
            dir_x = cosf(ang);
            dir_y = sinf(ang);
        }

        float desired_vx = dir_x * max_speed;
        float desired_vy = dir_y * max_speed;
        float dvx = desired_vx - org->vel_x[i];
        float dvy = desired_vy - org->vel_y[i];
        float dv_mag = sqrtf(dvx * dvx + dvy * dvy);
        float max_dv = max_accel * dt;
        if (dv_mag > max_dv && dv_mag > 1e-6f) {
            float scale = max_dv / dv_mag;
            dvx *= scale;
            dvy *= scale;
        }

        /* Semi-implicit Euler integration */
        float vx = org->vel_x[i] + dvx;
        float vy = org->vel_y[i] + dvy;
        float speed = sqrtf(vx * vx + vy * vy);
        if (speed > max_speed && speed > 1e-6f) {
            float scale = max_speed / speed;
            vx *= scale;
            vy *= scale;
        }

        eid_vec2_t pos = eid_vec2_make(px + vx * dt, py + vy * dt);
        eid_vec2_t vel = eid_vec2_make(vx, vy);
        eid_world_apply_boundary(&sim->world, &pos, &vel);

        org->pos_x[i] = pos.x;
        org->pos_y[i] = pos.y;
        org->vel_x[i] = vel.x;
        org->vel_y[i] = vel.y;
        if (vel.x * vel.x + vel.y * vel.y > 1e-5f) {
            org->orientation[i] = atan2f(vel.y, vel.x);
        }
    }
}

static void phase_interact_and_metabolize(eid_simulation_t* sim, float dt) {
    eid_organism_store_t* org = &sim->organisms;
    const eid_metabolism_config_t* m = &sim->config.metabolism;

    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i]) {
            continue;
        }

        float size = org->body_size[i];
        float mass = org->mass[i];
        float vx = org->vel_x[i];
        float vy = org->vel_y[i];
        float speed = sqrtf(vx * vx + vy * vy);

        /* Resource acquisition (consistent non-negative consumption). */
        float requested = m->consumption_rate * size * dt;
        float consumed = eid_world_consume_nutrient(&sim->world, org->pos_x[i], org->pos_y[i], requested);
        float energy_gain = consumed * m->nutrient_energy_gain;
        org->lifetime_food[i] += consumed;

        /* Metabolic costs: basal + movement (k_m * M^alpha * |v|^beta) + sensory. */
        float basal_cost = org->metabolic_rate[i] * dt;
        float move_cost = m->movement_coeff * powf(mass, m->mass_exponent) *
                          powf(speed, m->speed_exponent) * dt;
        float sense_cost = m->sensory_coeff * org->sensory_radius[i] * dt;

        float next_energy = org->energy[i] + energy_gain - (basal_cost + move_cost + sense_cost);
        if (next_energy > org->max_energy[i]) {
            next_energy = org->max_energy[i];
        }
        org->energy[i] = next_energy;
        org->age[i] += dt;
    }
}

static uint32_t phase_reproduction(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    uint32_t queue_len = 0U;

    /* Snapshot eligible parents before spawning to avoid same-tick newborn reproduction. */
    uint32_t limit = org->high_water;
    for (uint32_t i = 0; i < limit; ++i) {
        if (!org->pool.alive[i]) {
            continue;
        }
        float threshold = org->genomes[i].genes[EID_GENE_REPRO_THRESHOLD];
        if (org->energy[i] >= threshold && org->age[i] >= 2.0f) {
            if (queue_len < sim->repro_queue_capacity) {
                sim->repro_queue[queue_len++] = i;
            }
        }
    }

    uint32_t births = 0U;
    float cost_frac = sim->config.metabolism.repro_energy_cost;

    for (uint32_t q = 0; q < queue_len; ++q) {
        if (org->pool.alive_count >= org->capacity) {
            break;
        }
        uint32_t pi = sim->repro_queue[q];
        if (!org->pool.alive[pi]) {
            continue;
        }

        float parent_e = org->energy[pi];
        float threshold = org->genomes[pi].genes[EID_GENE_REPRO_THRESHOLD];
        if (parent_e < threshold) {
            continue;
        }

        float usable = parent_e * (1.0f - cost_frac);
        float child_e = usable * 0.5f;
        org->energy[pi] = usable - child_e;
        org->offspring_count[pi] += 1U;
        org->behaviour[pi] = (uint8_t)EID_BEHAV_REPRODUCE;

        eid_genome_t child_genome = org->genomes[pi];
        if (sim->config.mutation_enabled) {
            uint32_t muts = eid_genome_mutate(&child_genome, &sim->config.mutation, &sim->rng.mutation);
            sim->stats.total_mutations += (uint64_t)muts;
        }

        float angle = eid_rng_range_f32(&sim->rng.reproduction, 0.0f, EID_TWO_PI);
        float offset = 2.0f + org->body_size[pi];
        eid_vec2_t child_pos = eid_vec2_make(
            org->pos_x[pi] + cosf(angle) * offset,
            org->pos_y[pi] + sinf(angle) * offset
        );
        eid_vec2_t child_vel = eid_vec2_make(
            cosf(angle) * child_genome.genes[EID_GENE_MAX_SPEED] * 0.3f,
            sinf(angle) * child_genome.genes[EID_GENE_MAX_SPEED] * 0.3f
        );
        eid_world_apply_boundary(&sim->world, &child_pos, &child_vel);

        eid_spawn_params_t sp;
        sp.parent_id = org->id[pi];
        sp.species_id = org->species_id[pi];
        sp.generation = org->generation[pi] + 1U;
        sp.birth_tick = sim->timestep.tick;
        sp.position = child_pos;
        sp.velocity = child_vel;
        sp.initial_energy = child_e;
        sp.genome = &child_genome;

        eid_handle_t ch = eid_organism_spawn(org, &sp);
        if (ch.index != EIDOLON_INVALID_INDEX) {
            births += 1U;
        }
    }

    sim->stats.total_births += (uint64_t)births;
    return births;
}

static uint32_t phase_deaths_and_recycling(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    uint32_t deaths = 0U;
    float recycle = sim->config.metabolism.recycle_fraction;
    float inv_gain = (sim->config.metabolism.nutrient_energy_gain > 0.0f)
                         ? (1.0f / sim->config.metabolism.nutrient_energy_gain)
                         : 0.0f;

    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i]) {
            continue;
        }

        bool starved = (org->energy[i] <= 0.0f);
        bool too_old = (org->age[i] >= org->genomes[i].genes[EID_GENE_LIFESPAN]);

        if (!starved && !too_old) {
            continue;
        }

        if (starved) {
            sim->stats.deaths_starvation += 1ULL;
        } else {
            sim->stats.deaths_age += 1ULL;
        }

        if (sim->config.recycling_enabled) {
            float biomass = org->mass[i] * 2.5f;
            float remaining_e = (org->energy[i] > 0.0f) ? org->energy[i] : 0.0f;
            float recycled_nutrients = (biomass + remaining_e * inv_gain) * recycle;
            eid_world_deposit_nutrient(&sim->world, org->pos_x[i], org->pos_y[i], recycled_nutrients);
        }

        eid_handle_t h;
        h.index = i;
        h.generation = org->pool.generations[i];
        if (eid_organism_kill(org, h)) {
            deaths += 1U;
        }
    }

    sim->stats.total_deaths += (uint64_t)deaths;
    return deaths;
}

void eid_simulation_step(eid_simulation_t* sim) {
    if (!sim || sim->paused) {
        return;
    }

    float dt = (float)sim->timestep.fixed_dt;

    /* 1. Environmental field update (numerically stable diffusion + regen). */
    eid_world_diffuse_nutrients(&sim->world, dt);
    eid_world_regenerate_nutrients(&sim->world, dt);

    /* 2-4. Sensing, behaviour, steering, movement integration & boundary wrapping. */
    phase_sense_and_move(sim, dt);

    /* 5-6. Resource acquisition & metabolism. */
    phase_interact_and_metabolize(sim, dt);

    /* 7. Reproduction & mutation. */
    sim->stats.ticks_births = phase_reproduction(sim);

    /* 8. Ageing, death & nutrient recycling. */
    sim->stats.ticks_deaths = phase_deaths_and_recycling(sim);

    /* 9. Commit tick & collect statistics. */
    eid_timestep_commit_tick(&sim->timestep);
    collect_statistics(sim);
}

uint64_t eid_simulation_state_hash(const eid_simulation_t* sim) {
    uint64_t h = EID_FNV1A_OFFSET;
    h = eid_hash_u64(h, sim->timestep.tick);
    h = eid_world_hash(&sim->world, h);
    h = eid_organism_store_hash(&sim->organisms, h);
    return h;
}
