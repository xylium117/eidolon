#include "eidolon/core/simulation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/behaviour/utility_ai.h"
#include "eidolon/core/hash.h"
#include "eidolon/ecology/disturbances.h"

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
    cfg.tick_rate_hz = 10.0;
    cfg.initial_population = 120U;
    cfg.max_population = 4096U;
    cfg.initial_energy = 75.0f;
    cfg.mutation_enabled = true;
    cfg.recycling_enabled = true;
    cfg.predation_enabled = true;
    cfg.pheromones_enabled = true;
    cfg.initial_predator_fraction = 0.15f;
    cfg.speciation_threshold = 0.22f;
    cfg.worker_threads = 1U;
    cfg.world = eid_world_config_default();
    cfg.mutation = eid_mutation_params_default();
    cfg.metabolism = eid_metabolism_config_default();
    return cfg;
}

eid_status_t eid_sim_config_validate(const eid_sim_config_t* config) {
    if (!config) return EID_ERR_INVALID_ARG;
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

eid_handle_t eid_simulation_spawn_at(
    eid_simulation_t* sim,
    float x,
    float y,
    bool predator
) {
    if (!sim || sim->organisms.pool.alive_count >= sim->organisms.capacity) {
        return eid_handle_invalid();
    }
    eid_genome_t g;
    eid_genome_init_random(&g, &sim->rng.init);
    if (predator) {
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.70f, 0.96f);
        g.genes[EID_GENE_AGGRESSION] = eid_rng_range_f32(&sim->rng.init, 0.65f, 0.95f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 1.35f, 2.05f);
        g.genes[EID_GENE_MAX_SPEED] = eid_rng_range_f32(&sim->rng.init, 36.0f, 60.0f);
    } else {
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.02f, 0.25f);
    }
    eid_genome_clamp(&g);

    uint32_t sid = eid_species_classify(&sim->species, &g, 0U, sim->timestep.tick);
    float angle = eid_rng_range_f32(&sim->rng.init, 0.0f, EID_TWO_PI);
    float speed = eid_rng_range_f32(&sim->rng.init, 2.0f, g.genes[EID_GENE_MAX_SPEED] * 0.5f);

    eid_vec2_t pos = eid_vec2_make(x, y);
    eid_vec2_t vel = eid_vec2_make(cosf(angle) * speed, sinf(angle) * speed);
    eid_world_apply_boundary(&sim->world, &pos, &vel);

    eid_spawn_params_t sp;
    sp.parent_id = 0ULL;
    sp.species_id = sid;
    sp.generation = 0U;
    sp.birth_tick = sim->timestep.tick;
    sp.position = pos;
    sp.velocity = vel;
    sp.initial_energy = sim->config.initial_energy * (predator ? 1.25f : 1.0f);
    sp.genome = &g;
    return eid_organism_spawn(&sim->organisms, &sp);
}

static void spawn_initial_population(eid_simulation_t* sim) {
    uint32_t pred_target = sim->config.predation_enabled
                               ? (uint32_t)(sim->config.initial_population * sim->config.initial_predator_fraction)
                               : 0U;
    for (uint32_t i = 0; i < sim->config.initial_population; ++i) {
        float x = eid_rng_range_f32(&sim->rng.init, 0.0f, sim->world.config.width);
        float y = eid_rng_range_f32(&sim->rng.init, 0.0f, sim->world.config.height);
        bool is_pred = (i < pred_target);
        (void)eid_simulation_spawn_at(sim, x, y, is_pred);
    }
}

static void collect_statistics(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    uint32_t prev_pop = sim->stats.population;
    uint32_t prev_species = sim->stats.active_species;

    uint32_t alive = 0U;
    uint32_t herbs = 0U;
    uint32_t preds = 0U;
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
        if (!org->pool.alive[i]) continue;
        alive += 1U;
        if (org->genomes[i].genes[EID_GENE_FOOD_PREFERENCE] >= 0.45f) {
            preds += 1U;
        } else {
            herbs += 1U;
        }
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

    (void)eid_species_update_counts(&sim->species, org, sim->timestep.tick);
    eid_analytics_compute(&sim->analytics, org, &sim->species, prev_pop, prev_species);

    sim->stats.tick = sim->timestep.tick;
    sim->stats.population = alive;
    sim->stats.herbivore_count = herbs;
    sim->stats.predator_count = preds;
    sim->stats.active_species = sim->species.active_count;
    sim->stats.total_species = sim->species.count;
    sim->stats.species_entropy = sim->analytics.species_shannon_entropy;
    sim->stats.emergence_flags = sim->analytics.emergence_flags;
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
            if (var < 0.0) var = 0.0;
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
    if (st != EID_OK) return st;
    if (!sim) return EID_ERR_INVALID_ARG;

    memset(sim, 0, sizeof(*sim));
    sim->config = *config;
    if (sim->config.speciation_threshold <= 0.0f) {
        sim->config.speciation_threshold = 0.22f;
    }

    eid_rng_streams_init(&sim->rng, sim->config.seed);
    eid_timestep_init(&sim->timestep, sim->config.tick_rate_hz);

    st = eid_world_init(&sim->world, &sim->config.world, &sim->rng.world);
    if (st != EID_OK) return st;

    st = eid_organism_store_init(&sim->organisms, sim->config.max_population);
    if (st != EID_OK) {
        eid_simulation_destroy(sim);
        return st;
    }

    st = eid_spatial_grid_init(
        &sim->spatial_grid,
        sim->world.config.width,
        sim->world.config.height,
        32U,
        32U,
        sim->config.max_population
    );
    if (st != EID_OK) {
        eid_simulation_destroy(sim);
        return st;
    }

    st = eid_species_registry_init(&sim->species, 512U, sim->config.speciation_threshold);
    if (st != EID_OK) {
        eid_simulation_destroy(sim);
        return st;
    }

    sim->repro_queue_capacity = sim->config.max_population;
    sim->repro_queue = (uint32_t*)malloc(sim->repro_queue_capacity * sizeof(uint32_t));
    sim->hunt_target = (uint32_t*)malloc(sim->config.max_population * sizeof(uint32_t));
    sim->next_pos_x = (float*)malloc(sim->config.max_population * sizeof(float));
    sim->next_pos_y = (float*)malloc(sim->config.max_population * sizeof(float));
    sim->next_vel_x = (float*)malloc(sim->config.max_population * sizeof(float));
    sim->next_vel_y = (float*)malloc(sim->config.max_population * sizeof(float));
    if (!sim->repro_queue || !sim->hunt_target ||
        !sim->next_pos_x || !sim->next_pos_y || !sim->next_vel_x || !sim->next_vel_y) {
        eid_simulation_destroy(sim);
        return EID_ERR_OUT_OF_MEMORY;
    }

    if (sim->config.worker_threads > 1U) {
        sim->thread_pool = eid_thread_pool_create(sim->config.worker_threads);
    }

    spawn_initial_population(sim);
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);
    collect_statistics(sim);
    return EID_OK;
}

void eid_simulation_destroy(eid_simulation_t* sim) {
    if (!sim) return;
    eid_thread_pool_destroy(sim->thread_pool);
    free(sim->repro_queue);
    free(sim->hunt_target);
    free(sim->next_pos_x);
    free(sim->next_pos_y);
    free(sim->next_vel_x);
    free(sim->next_vel_y);
    eid_species_registry_destroy(&sim->species);
    eid_spatial_grid_destroy(&sim->spatial_grid);
    eid_organism_store_destroy(&sim->organisms);
    eid_world_destroy(&sim->world);
    memset(sim, 0, sizeof(*sim));
}

void eid_simulation_reset(eid_simulation_t* sim) {
    if (!sim) return;
    eid_rng_streams_init(&sim->rng, sim->config.seed);
    eid_timestep_reset(&sim->timestep);
    eid_world_reset(&sim->world, &sim->rng.world);
    eid_organism_store_reset(&sim->organisms);
    eid_species_registry_reset(&sim->species);
    memset(&sim->stats, 0, sizeof(sim->stats));
    sim->paused = false;

    spawn_initial_population(sim);
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);
    collect_statistics(sim);
}

void eid_simulation_set_threads(eid_simulation_t* sim, uint32_t num_threads) {
    if (!sim) return;
    if (num_threads <= 1U) {
        eid_thread_pool_destroy(sim->thread_pool);
        sim->thread_pool = NULL;
        sim->config.worker_threads = 1U;
        return;
    }
    if (sim->thread_pool && eid_thread_pool_size(sim->thread_pool) == num_threads) {
        return;
    }
    eid_thread_pool_destroy(sim->thread_pool);
    sim->thread_pool = eid_thread_pool_create(num_threads);
    sim->config.worker_threads = sim->thread_pool ? num_threads : 1U;
}

typedef struct sense_move_ctx {
    eid_simulation_t* sim;
    float dt;
    uint64_t tick;
} sense_move_ctx_t;

static float deterministic_wander_jitter(uint64_t tick, uint64_t org_id) {
    /* Stateless hash-based deterministic jitter — safe for parallel worker threads! */
    uint64_t h = (tick * 0x9e3779b97f4a7c15ULL) ^ (org_id * 0xbf58476d1ce4e5b9ULL);
    h ^= h >> 30U;
    h *= 0xbf58476d1ce4e5b9ULL;
    h ^= h >> 27U;
    float u = (float)((h >> 40U) & 0xFFFFFFU) * (1.0f / 16777216.0f);
    return (u - 0.5f) * 0.90f;
}

static void sense_and_move_range(uint32_t start, uint32_t end, void* user_data) {
    sense_move_ctx_t* ctx = (sense_move_ctx_t*)user_data;
    eid_simulation_t* sim = ctx->sim;
    float dt = ctx->dt;
    eid_organism_store_t* org = &sim->organisms;
    bool predation_on = sim->config.predation_enabled;
    bool pheromones_on = sim->config.pheromones_enabled;

    uint32_t neighbours[24];

    for (uint32_t i = start; i < end; ++i) {
        sim->hunt_target[i] = EIDOLON_INVALID_INDEX;
        if (!org->pool.alive[i]) continue;

        float px = org->pos_x[i];
        float py = org->pos_y[i];
        float sense_r = org->sensory_radius[i];
        float my_mass = org->mass[i];
        float my_pref = org->genomes[i].genes[EID_GENE_FOOD_PREFERENCE];

        float food = eid_world_sample_nutrient(&sim->world, px, py);
        eid_vec2_t food_grad = eid_world_nutrient_gradient(&sim->world, px, py);
        eid_vec2_t pher_grad = pheromones_on
                                   ? eid_world_pheromone_gradient(&sim->world, px, py)
                                   : eid_vec2_make(0.0f, 0.0f);

        org->sensed_food[i] = food;
        org->sensed_grad_x[i] = food_grad.x;
        org->sensed_grad_y[i] = food_grad.y;

        /* Spatial neighbour query for predator/prey awareness. */
        float threat_urgency = 0.0f;
        eid_vec2_t threat_dir = eid_vec2_make(0.0f, 0.0f);
        float prey_opp = 0.0f;
        eid_vec2_t prey_dir = eid_vec2_make(0.0f, 0.0f);
        uint32_t best_prey = EIDOLON_INVALID_INDEX;

        if (predation_on && sense_r > 1.0f) {
            uint32_t n_found = eid_spatial_grid_query_radius(
                &sim->spatial_grid, &sim->world, org,
                px, py, sense_r, i, neighbours, 24U
            );
            float best_threat_d2 = sense_r * sense_r;
            float best_prey_d2 = sense_r * sense_r;

            for (uint32_t k = 0; k < n_found; ++k) {
                uint32_t j = neighbours[k];
                float other_mass = org->mass[j];
                float other_pref = org->genomes[j].genes[EID_GENE_FOOD_PREFERENCE];
                eid_vec2_t delta = eid_world_delta(
                    &sim->world,
                    eid_vec2_make(px, py),
                    eid_vec2_make(org->pos_x[j], org->pos_y[j])
                );
                float d2 = delta.x * delta.x + delta.y * delta.y;

                /* Threat: larger carnivore */
                if (other_pref >= 0.45f && other_mass >= my_mass * 0.70f && d2 < best_threat_d2) {
                    best_threat_d2 = d2;
                    float dist = sqrtf(d2 + 1e-6f);
                    threat_urgency = 1.0f - (dist / sense_r);
                    threat_dir = eid_vec2_make(-delta.x / dist, -delta.y / dist);
                }

                /* Prey: if I'm carnivorous/omnivorous and target is smaller & different species */
                if (my_pref >= 0.45f && my_mass >= other_mass * 0.70f &&
                    org->species_id[j] != org->species_id[i] && d2 < best_prey_d2) {
                    best_prey_d2 = d2;
                    float dist = sqrtf(d2 + 1e-6f);
                    prey_opp = 1.0f - (dist / sense_r);
                    prey_dir = eid_vec2_make(delta.x / dist, delta.y / dist);
                    best_prey = j;
                }
            }
        }

        float max_e = (org->max_energy[i] > 1e-4f) ? org->max_energy[i] : 1.0f;
        float e_norm = org->energy[i] / max_e;
        if (e_norm < 0.0f) e_norm = 0.0f;
        if (e_norm > 1.0f) e_norm = 1.0f;

        float food_grad_mag = sqrtf(food_grad.x * food_grad.x + food_grad.y * food_grad.y);
        float pher_grad_mag = sqrtf(pher_grad.x * pher_grad.x + pher_grad.y * pher_grad.y);

        eid_utility_inputs_t ui;
        ui.hunger = 1.0f - e_norm;
        ui.food_grad_mag = (food_grad_mag > 1.0f) ? 1.0f : food_grad_mag;
        ui.threat_urgency = threat_urgency;
        ui.prey_opportunity = prey_opp;
        ui.signal_strength = (pher_grad_mag * 8.0f > 1.0f) ? 1.0f : (pher_grad_mag * 8.0f);
        ui.ready_to_repro = (org->energy[i] >= org->genomes[i].genes[EID_GENE_REPRO_THRESHOLD]) ? 1.0f : 0.0f;

        eid_utility_scores_t us;
        eid_utility_evaluate(&org->genomes[i], &ui, &us);
        org->behaviour[i] = (uint8_t)us.selected;

        float max_speed = org->genomes[i].genes[EID_GENE_MAX_SPEED];
        float max_accel = org->genomes[i].genes[EID_GENE_ACCELERATION];
        float target_speed = max_speed;
        float dir_x = cosf(org->orientation[i]);
        float dir_y = sinf(org->orientation[i]);

        switch (us.selected) {
            case EID_EXT_FLEE:
                dir_x = threat_dir.x;
                dir_y = threat_dir.y;
                target_speed = max_speed;
                break;
            case EID_EXT_HUNT:
                if (best_prey != EIDOLON_INVALID_INDEX) {
                    dir_x = prey_dir.x;
                    dir_y = prey_dir.y;
                    sim->hunt_target[i] = best_prey;
                    target_speed = max_speed;
                }
                break;
            case EID_EXT_FORAGE:
                if (food_grad_mag > 1e-4f) {
                    dir_x = food_grad.x / food_grad_mag;
                    dir_y = food_grad.y / food_grad_mag;
                    target_speed = max_speed * 0.85f;
                }
                break;
            case EID_EXT_FOLLOW_SIGNAL:
                if (pher_grad_mag > 1e-4f) {
                    dir_x = pher_grad.x / pher_grad_mag;
                    dir_y = pher_grad.y / pher_grad_mag;
                    target_speed = max_speed * 0.80f;
                }
                break;
            case EID_EXT_REST:
                target_speed = max_speed * 0.15f;
                break;
            case EID_EXT_WANDER:
            case EID_EXT_REPRODUCE:
            default: {
                float ang = org->orientation[i] + deterministic_wander_jitter(ctx->tick, org->id[i]);
                dir_x = cosf(ang);
                dir_y = sinf(ang);
                target_speed = max_speed * 0.70f;
                break;
            }
        }

        float desired_vx = dir_x * target_speed;
        float desired_vy = dir_y * target_speed;
        float dvx = desired_vx - org->vel_x[i];
        float dvy = desired_vy - org->vel_y[i];
        float dv_mag = sqrtf(dvx * dvx + dvy * dvy);
        float max_dv = max_accel * dt;
        if (dv_mag > max_dv && dv_mag > 1e-6f) {
            float scale = max_dv / dv_mag;
            dvx *= scale;
            dvy *= scale;
        }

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

        /* Write to double-buffered scratch arrays so parallel readers see consistent pos_x/y. */
        sim->next_pos_x[i] = pos.x;
        sim->next_pos_y[i] = pos.y;
        sim->next_vel_x[i] = vel.x;
        sim->next_vel_y[i] = vel.y;
    }
}

static void commit_movement(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i]) continue;
        org->pos_x[i] = sim->next_pos_x[i];
        org->pos_y[i] = sim->next_pos_y[i];
        org->vel_x[i] = sim->next_vel_x[i];
        org->vel_y[i] = sim->next_vel_y[i];
        float vx = org->vel_x[i];
        float vy = org->vel_y[i];
        if (vx * vx + vy * vy > 1e-5f) {
            org->orientation[i] = atan2f(vy, vx);
        }
    }
}

static void phase_interact_and_metabolize(eid_simulation_t* sim, float dt) {
    eid_organism_store_t* org = &sim->organisms;
    const eid_metabolism_config_t* m = &sim->config.metabolism;
    bool predation_on = sim->config.predation_enabled;
    bool pheromones_on = sim->config.pheromones_enabled;

    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i]) continue;

        float size = org->body_size[i];
        float mass = org->mass[i];
        float vx = org->vel_x[i];
        float vy = org->vel_y[i];
        float speed = sqrtf(vx * vx + vy * vy);
        float food_pref = org->genomes[i].genes[EID_GENE_FOOD_PREFERENCE];

        /* 1. Grazing consumption (carnivores graze much less efficiently). */
        float graze_eff = 1.0f - 0.65f * food_pref;
        float requested = m->consumption_rate * size * graze_eff * dt;
        float consumed = eid_world_consume_nutrient(&sim->world, org->pos_x[i], org->pos_y[i], requested);
        float energy_gain = consumed * m->nutrient_energy_gain;
        org->lifetime_food[i] += consumed;

        /* 2. Predation attempt when hunting and within contact range. */
        if (predation_on && sim->hunt_target[i] != EIDOLON_INVALID_INDEX) {
            uint32_t target = sim->hunt_target[i];
            if (target < org->high_water && org->pool.alive[target]) {
                eid_vec2_t d = eid_world_delta(
                    &sim->world,
                    eid_vec2_make(org->pos_x[i], org->pos_y[i]),
                    eid_vec2_make(org->pos_x[target], org->pos_y[target])
                );
                float attack_range = 4.5f + (size + org->body_size[target]) * 2.0f;
                if (d.x * d.x + d.y * d.y <= attack_range * attack_range) {
                    if (eid_ecology_resolve_predation(sim, i, target, dt)) {
                        sim->stats.deaths_predation += 1ULL;
                        sim->stats.total_deaths += 1ULL;
                    }
                }
            }
        }

        /* 3. Chemical pheromone signalling on foraging/fleeing. */
        if (pheromones_on &&
            (org->behaviour[i] == (uint8_t)EID_EXT_FORAGE ||
             org->behaviour[i] == (uint8_t)EID_EXT_FLEE)) {
            float sig = org->genomes[i].genes[EID_GENE_CHEM_SIGNALLING] * 0.25f * dt;
            eid_world_deposit_pheromone(&sim->world, org->pos_x[i], org->pos_y[i], sig);
        }

        /* 4. Toxicity stress damage. */
        float local_tox = eid_world_sample_toxicity(&sim->world, org->pos_x[i], org->pos_y[i]);
        if (local_tox > 0.02f) {
            float resist = org->genomes[i].genes[EID_GENE_TOXICITY_RESISTANCE];
            float dmg = local_tox * (1.0f - 0.85f * resist) * 0.45f * dt;
            org->health[i] -= dmg;
        } else if (org->health[i] < 1.0f) {
            org->health[i] += 0.05f * dt;
            if (org->health[i] > 1.0f) org->health[i] = 1.0f;
        }

        /* 5. Metabolic budget: basal + movement + sensing. */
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

    uint32_t limit = org->high_water;
    for (uint32_t i = 0; i < limit; ++i) {
        if (!org->pool.alive[i]) continue;
        float threshold = org->genomes[i].genes[EID_GENE_REPRO_THRESHOLD];
        if (org->energy[i] >= threshold && org->age[i] >= 2.0f && org->health[i] > 0.35f) {
            if (queue_len < sim->repro_queue_capacity) {
                sim->repro_queue[queue_len++] = i;
            }
        }
    }

    uint32_t births = 0U;
    float cost_frac = sim->config.metabolism.repro_energy_cost;

    for (uint32_t q = 0; q < queue_len; ++q) {
        if (org->pool.alive_count >= org->capacity) break;
        uint32_t pi = sim->repro_queue[q];
        if (!org->pool.alive[pi]) continue;

        float parent_e = org->energy[pi];
        float threshold = org->genomes[pi].genes[EID_GENE_REPRO_THRESHOLD];
        if (parent_e < threshold) continue;

        float usable = parent_e * (1.0f - cost_frac);
        float child_e = usable * 0.5f;
        org->energy[pi] = usable - child_e;
        org->offspring_count[pi] += 1U;
        org->behaviour[pi] = (uint8_t)EID_EXT_REPRODUCE;

        eid_genome_t child_genome = org->genomes[pi];
        if (sim->config.mutation_enabled) {
            uint32_t muts = eid_genome_mutate(&child_genome, &sim->config.mutation, &sim->rng.mutation);
            sim->stats.total_mutations += (uint64_t)muts;
        }

        uint32_t child_species = eid_species_classify(
            &sim->species, &child_genome, org->species_id[pi], sim->timestep.tick
        );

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
        sp.species_id = child_species;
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
        if (!org->pool.alive[i]) continue;

        bool starved = (org->energy[i] <= 0.0f);
        bool poisoned = (org->health[i] <= 0.0f);
        bool too_old = (org->age[i] >= org->genomes[i].genes[EID_GENE_LIFESPAN]);

        if (!starved && !poisoned && !too_old) continue;

        if (poisoned) {
            sim->stats.deaths_toxicity += 1ULL;
        } else if (starved) {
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
    if (!sim || sim->paused) return;

    float dt = (float)sim->timestep.fixed_dt;

    /* 1. Environmental fields (nutrients + toxicity + pheromones). */
    eid_world_diffuse_nutrients(&sim->world, dt);
    eid_world_regenerate_nutrients(&sim->world, dt);
    eid_world_update_secondary_fields(&sim->world, dt);

    /* 2. Rebuild spatial partitioning index for O(1) local neighbour queries. */
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);

    /* 3. Sensing, Utility AI, and movement integration (race-free parallelizable). */
    sense_move_ctx_t ctx = {sim, dt, sim->timestep.tick};
    eid_thread_pool_parallel_for(
        sim->thread_pool,
        sim->organisms.high_water,
        128U,
        sense_and_move_range,
        &ctx
    );
    commit_movement(sim);

    /* 4. Grazing, predation, pheromones, toxicity damage, and metabolism. */
    phase_interact_and_metabolize(sim, dt);

    /* 5. Reproduction, mutation, and emergent speciation. */
    sim->stats.ticks_births = phase_reproduction(sim);

    /* 6. Ageing, mortality, and nutrient recycling. */
    sim->stats.ticks_deaths = phase_deaths_and_recycling(sim);

    /* 7. Commit tick & collect live analytics. */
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
