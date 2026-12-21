#include "eidolon/core/simulation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/behaviour/utility_ai.h"
#include "eidolon/core/hash.h"
#include "eidolon/ecology/disturbances.h"

#define EID_TWO_PI 6.28318530717958647692f

static float clamp_f32(float v, float lo, float hi) {
    if (v < lo)
        return lo;
    if (v > hi)
        return hi;
    return v;
}

eid_metabolism_config_t eid_metabolism_config_default(void) {
    eid_metabolism_config_t m;
    m.movement_coeff = 0.0028f;
    m.mass_exponent = 0.75f;
    m.speed_exponent = 2.0f;
    m.sensory_coeff = 0.012f;
    m.consumption_rate = 1.75f;
    m.nutrient_energy_gain = 10.5f;
    m.recycle_fraction = 0.70f;
    m.repro_energy_cost = 0.14f;
    return m;
}

eid_sim_config_t eid_sim_config_default(void) {
    eid_sim_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.seed = 12345ULL;
    cfg.tick_rate_hz = 10.0;
    cfg.initial_population = 140U;
    cfg.max_population = 4096U;
    cfg.initial_energy = 80.0f;
    cfg.mutation_enabled = true;
    cfg.recycling_enabled = true;
    cfg.predation_enabled = true;
    cfg.pheromones_enabled = true;
    cfg.sexual_reproduction = true;
    cfg.pathogens_enabled = true;
    cfg.seasons_enabled = true;
    cfg.use_neural_brains = false;
    cfg.fast_realtime_mode = false;
    cfg.gpu_compute_fields = false;
    cfg.initial_predator_fraction = 0.16f;
    cfg.speciation_threshold = 0.24f;
    cfg.worker_threads = 1U;
    cfg.world = eid_world_config_default();
    cfg.mutation = eid_mutation_params_default();
    cfg.metabolism = eid_metabolism_config_default();
    return cfg;
}

eid_status_t eid_sim_config_validate(const eid_sim_config_t* config) {
    if (!config)
        return EID_ERR_INVALID_ARG;
    if (config->tick_rate_hz <= 0.0 || config->max_population == 0U ||
        config->initial_population > config->max_population || config->initial_energy <= 0.0f) {
        return EID_ERR_INVALID_ARG;
    }
    if (config->world.width <= 0.0f || config->world.height <= 0.0f ||
        config->world.grid_width == 0U || config->world.grid_height == 0U) {
        return EID_ERR_INVALID_ARG;
    }
    if (config->metabolism.recycle_fraction < 0.0f || config->metabolism.recycle_fraction > 1.0f ||
        config->metabolism.repro_energy_cost < 0.0f ||
        config->metabolism.repro_energy_cost >= 1.0f) {
        return EID_ERR_INVALID_ARG;
    }
    return EID_OK;
}

/**
 * Asymmetric biological Thermal Performance Curve (TPC) in [0.15, 1.0].
 * Cold slows metabolism/speed gently; overheating drops performance sharply.
 */
static float thermal_performance(float local_temp, float opt_temp, float tol) {
    if (tol < 2.0f)
        tol = 2.0f;
    float diff = local_temp - opt_temp;
    float norm = diff / tol;
    float perf = (diff <= 0.0f) ? expf(-0.45f * norm * norm) : expf(-1.40f * norm * norm);
    return clamp_f32(perf, 0.15f, 1.0f);
}

eid_handle_t eid_simulation_spawn_guild(eid_simulation_t* sim, float x, float y, int guild) {
    if (!sim || sim->organisms.pool.alive_count >= sim->organisms.capacity) {
        return eid_handle_invalid();
    }
    eid_genome_t g;
    eid_genome_init_random(&g, &sim->rng.init);

    float local_temp = eid_world_sample_temperature(&sim->world, x, y);
    g.genes[EID_GENE_OPTIMAL_TEMP] =
        clamp_f32(local_temp + eid_rng_gaussian(&sim->rng.init, 0.0f, 2.0f), 4.0f, 36.0f);

    if (guild == 1) {
        /* Strict Carnivore Predator */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.78f, 0.96f);
        g.genes[EID_GENE_AGGRESSION] = eid_rng_range_f32(&sim->rng.init, 0.70f, 0.95f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 1.35f, 1.90f);
        g.genes[EID_GENE_MAX_SPEED] = eid_rng_range_f32(&sim->rng.init, 40.0f, 62.0f);
        g.genes[EID_GENE_REPRO_THRESHOLD] = eid_rng_range_f32(&sim->rng.init, 120.0f, 155.0f);
        g.genes[EID_GENE_DETRITIVORY] = eid_rng_range_f32(&sim->rng.init, 0.05f, 0.20f);
        g.genes[EID_GENE_ARMOR] = eid_rng_range_f32(&sim->rng.init, 0.10f, 0.30f);
        g.genes[EID_GENE_SYMBIOSIS] = 0.05f;
        g.genes[EID_GENE_PARASITISM] = 0.05f;
        g.genes[EID_GENE_AQUATIC] = 0.15f;
        g.genes[EID_GENE_VENOM] = eid_rng_range_f32(&sim->rng.init, 0.30f, 0.70f);
    } else if (guild == 2) {
        /* Detritivore / Scavenger */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.10f, 0.30f);
        g.genes[EID_GENE_DETRITIVORY] = eid_rng_range_f32(&sim->rng.init, 0.75f, 0.98f);
        g.genes[EID_GENE_TOXICITY_RESISTANCE] = eid_rng_range_f32(&sim->rng.init, 0.55f, 0.90f);
        g.genes[EID_GENE_ARMOR] = eid_rng_range_f32(&sim->rng.init, 0.35f, 0.65f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 0.75f, 1.25f);
        g.genes[EID_GENE_SYMBIOSIS] = 0.10f;
        g.genes[EID_GENE_PARASITISM] = 0.05f;
        g.genes[EID_GENE_AQUATIC] = 0.15f;
    } else if (guild == 3) {
        /* Armored Temperate/Warm Grazer */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.02f, 0.15f);
        g.genes[EID_GENE_ARMOR] = eid_rng_range_f32(&sim->rng.init, 0.45f, 0.80f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 1.05f, 1.50f);
        g.genes[EID_GENE_METABOLIC_EFFICIENCY] = eid_rng_range_f32(&sim->rng.init, 1.15f, 1.65f);
        g.genes[EID_GENE_DETRITIVORY] = eid_rng_range_f32(&sim->rng.init, 0.05f, 0.20f);
        g.genes[EID_GENE_SYMBIOSIS] = 0.15f;
        g.genes[EID_GENE_PARASITISM] = 0.05f;
        g.genes[EID_GENE_AQUATIC] = 0.15f;
        g.genes[EID_GENE_PARENTAL_CARE] = eid_rng_range_f32(&sim->rng.init, 0.50f, 0.85f);
    } else if (guild == 4) {
        /* Mutualistic Symbiont Cleaner & Pollinator */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.04f, 0.18f);
        g.genes[EID_GENE_SYMBIOSIS] = eid_rng_range_f32(&sim->rng.init, 0.75f, 0.96f);
        g.genes[EID_GENE_SOCIAL_ATTRACTION] = eid_rng_range_f32(&sim->rng.init, 0.65f, 0.95f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 0.58f, 0.85f);
        g.genes[EID_GENE_METABOLIC_EFFICIENCY] = eid_rng_range_f32(&sim->rng.init, 1.20f, 1.70f);
        g.genes[EID_GENE_PARASITISM] = 0.02f;
        g.genes[EID_GENE_AQUATIC] = 0.15f;
    } else if (guild == 5) {
        /* Macro-Parasite */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.12f, 0.32f);
        g.genes[EID_GENE_PARASITISM] = eid_rng_range_f32(&sim->rng.init, 0.78f, 0.98f);
        g.genes[EID_GENE_SOCIAL_ATTRACTION] = eid_rng_range_f32(&sim->rng.init, 0.60f, 0.90f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 0.55f, 0.80f);
        g.genes[EID_GENE_MAX_SPEED] = eid_rng_range_f32(&sim->rng.init, 36.0f, 56.0f);
        g.genes[EID_GENE_SYMBIOSIS] = 0.02f;
        g.genes[EID_GENE_AQUATIC] = 0.15f;
    } else if (guild == 6) {
        /* Aquatic Plankton Swimmer */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.02f, 0.15f);
        g.genes[EID_GENE_AQUATIC] = eid_rng_range_f32(&sim->rng.init, 0.72f, 0.96f);
        g.genes[EID_GENE_SOCIAL_ATTRACTION] = eid_rng_range_f32(&sim->rng.init, 0.55f, 0.90f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 0.65f, 1.10f);
        g.genes[EID_GENE_MAX_SPEED] = eid_rng_range_f32(&sim->rng.init, 30.0f, 50.0f);
        g.genes[EID_GENE_SYMBIOSIS] = 0.12f;
        g.genes[EID_GENE_PARASITISM] = 0.04f;
    } else {
        /* Agile Camouflaged Herding Grazer */
        g.genes[EID_GENE_FOOD_PREFERENCE] = eid_rng_range_f32(&sim->rng.init, 0.02f, 0.16f);
        g.genes[EID_GENE_CAMOUFLAGE] = eid_rng_range_f32(&sim->rng.init, 0.45f, 0.85f);
        g.genes[EID_GENE_FEAR_RESPONSE] = eid_rng_range_f32(&sim->rng.init, 0.65f, 0.95f);
        g.genes[EID_GENE_SOCIAL_ATTRACTION] = eid_rng_range_f32(&sim->rng.init, 0.55f, 0.85f);
        g.genes[EID_GENE_MAX_SPEED] = eid_rng_range_f32(&sim->rng.init, 32.0f, 52.0f);
        g.genes[EID_GENE_BODY_SIZE] = eid_rng_range_f32(&sim->rng.init, 0.70f, 1.05f);
        g.genes[EID_GENE_DETRITIVORY] = eid_rng_range_f32(&sim->rng.init, 0.05f, 0.20f);
        g.genes[EID_GENE_SYMBIOSIS] = 0.15f;
        g.genes[EID_GENE_PARASITISM] = 0.05f;
        g.genes[EID_GENE_AQUATIC] = 0.15f;
    }
    eid_genome_clamp(&g);

    eid_diploid_genome_t dip;
    eid_diploid_from_haploid(&dip, &g);
    eid_neural_net_t brain;
    eid_nn_init_random(&brain, &sim->rng.init, 0.65f);

    uint32_t sid = eid_species_classify(&sim->species, &g, 0U, sim->timestep.tick);
    float angle = eid_rng_range_f32(&sim->rng.init, 0.0f, EID_TWO_PI);
    float speed = eid_rng_range_f32(&sim->rng.init, 2.0f, g.genes[EID_GENE_MAX_SPEED] * 0.5f);

    eid_vec2_t pos = eid_vec2_make(x, y);
    eid_vec2_t vel = eid_vec2_make(cosf(angle) * speed, sinf(angle) * speed);
    eid_world_apply_boundary(&sim->world, &pos, &vel);

    eid_spawn_params_t sp;
    memset(&sp, 0, sizeof(sp));
    sp.parent_id = 0ULL;
    sp.parent_b_id = 0ULL;
    sp.species_id = sid;
    sp.generation = 0U;
    sp.birth_tick = sim->timestep.tick;
    sp.position = pos;
    sp.velocity = vel;
    sp.initial_energy = sim->config.initial_energy * (guild == 1 ? 1.35f : 1.0f);
    sp.initial_growth = 1.0f;
    sp.genome = &g;
    sp.diploid = &dip;
    sp.brain = &brain;
    eid_handle_t h = eid_organism_spawn(&sim->organisms, &sp);
    if (h.index != EIDOLON_INVALID_INDEX) {
        eid_lineage_record_birth(&sim->lineage, sim->organisms.id[h.index], 0ULL, 0ULL, sid, 0U,
                                 sim->timestep.tick, &g, NULL);
    }
    return h;
}

eid_handle_t eid_simulation_spawn_at(eid_simulation_t* sim, float x, float y, bool predator) {
    return eid_simulation_spawn_guild(sim, x, y, predator ? 1 : 0);
}

static void spawn_initial_population(eid_simulation_t* sim) {
    uint32_t total = sim->config.initial_population;
    uint32_t pred_n = sim->config.predation_enabled
                          ? (uint32_t)(total * sim->config.initial_predator_fraction)
                          : 0U;
    uint32_t scav_n = total / 7U;
    uint32_t sym_n = total / 7U;
    uint32_t par_n = total / 9U;
    uint32_t aqua_n = total / 6U;

    for (uint32_t i = 0; i < total; ++i) {
        float x = eid_rng_range_f32(&sim->rng.init, 0.0f, sim->world.config.width);
        float y = eid_rng_range_f32(&sim->rng.init, 0.0f, sim->world.config.height);
        int guild = 0;
        if (i < pred_n) {
            guild = 1; /* Carnivore Predator */
        } else if (i < pred_n + scav_n) {
            guild = 2; /* Scavenger / Detritivore */
        } else if (i < pred_n + scav_n + sym_n) {
            guild = 4; /* Mutualistic Symbiont */
        } else if (i < pred_n + scav_n + sym_n + par_n) {
            guild = 5; /* Macro-Parasite */
        } else if (i < pred_n + scav_n + sym_n + par_n + aqua_n) {
            guild = 6; /* Aquatic Plankton Swimmer */
        } else if ((i & 1U) == 0U) {
            y = eid_rng_range_f32(&sim->rng.init, sim->world.config.height * 0.28f,
                                  sim->world.config.height * 0.72f);
            guild = 3; /* Armored Grazer */
        } else {
            guild = 0; /* Agile Camouflaged Grazer */
        }
        (void)eid_simulation_spawn_guild(sim, x, y, guild);
    }
}

static void collect_statistics(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    uint32_t prev_pop = sim->stats.population;
    uint32_t prev_species = sim->stats.active_species;

    uint32_t alive = 0U, herbs = 0U, preds = 0U, scavs = 0U, syms = 0U, pars = 0U, inf = 0U;
    double sum_energy = 0.0, sum_gen = 0.0, sum_age = 0.0;
    double sum_speed = 0.0, sum_size = 0.0, sum_eff = 0.0, sum_sense = 0.0;
    double trait_sum[EID_GENE_COUNT] = {0.0};
    double trait_sq_sum[EID_GENE_COUNT] = {0.0};

    bool full_analytics =
        (!sim->config.fast_realtime_mode) || ((sim->timestep.tick % 10ULL) == 0ULL);

    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i])
            continue;
        alive += 1U;
        float fp = org->genomes[i].genes[EID_GENE_FOOD_PREFERENCE];
        float det = org->genomes[i].genes[EID_GENE_DETRITIVORY];
        float sym = org->genomes[i].genes[EID_GENE_SYMBIOSIS];
        float par = org->genomes[i].genes[EID_GENE_PARASITISM];
        if (fp >= 0.55f)
            preds += 1U;
        else if (sym >= 0.55f)
            syms += 1U;
        else if (par >= 0.55f)
            pars += 1U;
        else if (det >= 0.55f)
            scavs += 1U;
        else
            herbs += 1U;
        if (org->infected[i])
            inf += 1U;

        sum_energy += (double)org->energy[i];
        sum_gen += (double)org->generation[i];
        sum_age += (double)org->age[i];
        sum_speed += (double)org->genomes[i].genes[EID_GENE_MAX_SPEED];
        sum_size += (double)org->body_size[i];
        sum_eff += (double)org->genomes[i].genes[EID_GENE_METABOLIC_EFFICIENCY];
        sum_sense += (double)org->sensory_radius[i];

        if (full_analytics) {
            for (int g = 0; g < EID_GENE_COUNT; ++g) {
                double nv =
                    (double)eid_genome_normalize_gene((eid_gene_id_t)g, org->genomes[i].genes[g]);
                trait_sum[g] += nv;
                trait_sq_sum[g] += nv * nv;
            }
        }
    }

    (void)eid_species_update_counts(&sim->species, org, sim->timestep.tick);
    eid_analytics_compute(&sim->analytics, org, &sim->species, prev_pop, prev_species);

    sim->stats.tick = sim->timestep.tick;
    sim->stats.population = alive;
    sim->stats.herbivore_count = herbs;
    sim->stats.predator_count = preds;
    sim->stats.scavenger_count = scavs;
    sim->stats.symbiont_count = syms;
    sim->stats.parasite_count = pars;
    sim->stats.infected_count = inf;
    sim->stats.active_species = sim->species.active_count;
    sim->stats.total_species = sim->species.count;
    sim->stats.species_entropy = sim->analytics.species_shannon_entropy;
    sim->stats.emergence_flags = sim->analytics.emergence_flags;
    sim->stats.total_organism_energy = sum_energy;
    sim->stats.total_world_nutrients = eid_world_recompute_total_nutrients(&sim->world);
    sim->stats.total_world_carrion = sim->world.total_carrion;
    sim->stats.current_light = sim->world.current_light;
    sim->stats.seasonal_temp_offset = sim->world.seasonal_temp_offset;
    sim->stats.oxygen = sim->world.oxygen;
    sim->stats.co2 = sim->world.co2;
    sim->stats.rainfall = sim->world.rainfall;
    sim->stats.epoch_temp_offset = sim->world.epoch_temp_offset;
    sim->stats.sea_level = sim->world.sea_level;
    sim->stats.volcanic_activity = sim->world.volcanic_activity;
    sim->stats.epoch_index = sim->world.epoch_index;

    if (alive > 0U) {
        double inv = 1.0 / (double)alive;
        sim->stats.mean_generation = (float)(sum_gen * inv);
        sim->stats.mean_age = (float)(sum_age * inv);
        sim->stats.mean_speed = (float)(sum_speed * inv);
        sim->stats.mean_body_size = (float)(sum_size * inv);
        sim->stats.mean_efficiency = (float)(sum_eff * inv);
        sim->stats.mean_sensory_radius = (float)(sum_sense * inv);

        if (full_analytics) {
            double total_var = 0.0;
            for (int g = 0; g < EID_GENE_COUNT; ++g) {
                double mean = trait_sum[g] * inv;
                double var = trait_sq_sum[g] * inv - mean * mean;
                if (var < 0.0)
                    var = 0.0;
                total_var += var;
            }
            sim->stats.genetic_variance = (float)(total_var / (double)EID_GENE_COUNT);
        }
    } else {
        sim->stats.mean_generation = 0.0f;
        sim->stats.mean_age = 0.0f;
        sim->stats.mean_speed = 0.0f;
        sim->stats.mean_body_size = 0.0f;
        sim->stats.mean_efficiency = 0.0f;
        sim->stats.mean_sensory_radius = 0.0f;
        sim->stats.genetic_variance = 0.0f;
    }

    if (full_analytics) {
        sim->stats.state_hash = eid_simulation_state_hash(sim);
    }
}

eid_status_t eid_simulation_init(eid_simulation_t* sim, const eid_sim_config_t* config) {
    eid_status_t st = eid_sim_config_validate(config);
    if (st != EID_OK)
        return st;
    if (!sim)
        return EID_ERR_INVALID_ARG;

    memset(sim, 0, sizeof(*sim));
    sim->config = *config;
    if (sim->config.speciation_threshold <= 0.0f) {
        sim->config.speciation_threshold = 0.24f;
    }

    eid_rng_streams_init(&sim->rng, sim->config.seed);
    eid_timestep_init(&sim->timestep, sim->config.tick_rate_hz);

    st = eid_world_init(&sim->world, &sim->config.world, &sim->rng.world);
    if (st != EID_OK)
        return st;

    st = eid_organism_store_init(&sim->organisms, sim->config.max_population);
    if (st != EID_OK) {
        eid_simulation_destroy(sim);
        return st;
    }

    st = eid_spatial_grid_init(&sim->spatial_grid, sim->world.config.width,
                               sim->world.config.height, 32U, 32U, sim->config.max_population);
    if (st != EID_OK) {
        eid_simulation_destroy(sim);
        return st;
    }

    st = eid_species_registry_init(&sim->species, 512U, sim->config.speciation_threshold);
    if (st != EID_OK) {
        eid_simulation_destroy(sim);
        return st;
    }

    st = eid_lineage_log_init(&sim->lineage, 262144U);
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
    if (!sim->repro_queue || !sim->hunt_target || !sim->next_pos_x || !sim->next_pos_y ||
        !sim->next_vel_x || !sim->next_vel_y) {
        eid_simulation_destroy(sim);
        return EID_ERR_OUT_OF_MEMORY;
    }

    if (sim->config.worker_threads > 1U) {
        sim->thread_pool = eid_thread_pool_create(sim->config.worker_threads);
    }

    eid_food_web_reset(&sim->food_web);
    spawn_initial_population(sim);
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);
    collect_statistics(sim);
    return EID_OK;
}

void eid_simulation_destroy(eid_simulation_t* sim) {
    if (!sim)
        return;
    eid_thread_pool_destroy(sim->thread_pool);
    free(sim->repro_queue);
    free(sim->hunt_target);
    free(sim->next_pos_x);
    free(sim->next_pos_y);
    free(sim->next_vel_x);
    free(sim->next_vel_y);
    eid_species_registry_destroy(&sim->species);
    eid_lineage_log_destroy(&sim->lineage);
    eid_spatial_grid_destroy(&sim->spatial_grid);
    eid_organism_store_destroy(&sim->organisms);
    eid_world_destroy(&sim->world);
    memset(sim, 0, sizeof(*sim));
}

void eid_simulation_reset(eid_simulation_t* sim) {
    if (!sim)
        return;
    eid_rng_streams_init(&sim->rng, sim->config.seed);
    eid_timestep_reset(&sim->timestep);
    eid_world_reset(&sim->world, &sim->rng.world);
    eid_organism_store_reset(&sim->organisms);
    eid_species_registry_reset(&sim->species);
    eid_lineage_log_reset(&sim->lineage);
    eid_food_web_reset(&sim->food_web);
    memset(&sim->stats, 0, sizeof(sim->stats));
    sim->paused = false;

    eid_food_web_reset(&sim->food_web);
    spawn_initial_population(sim);
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);
    collect_statistics(sim);
}

void eid_simulation_set_threads(eid_simulation_t* sim, uint32_t num_threads) {
    if (!sim)
        return;
    if (num_threads <= 1U) {
        eid_thread_pool_destroy(sim->thread_pool);
        sim->thread_pool = NULL;
        sim->config.worker_threads = 1U;
        return;
    }
    if (sim->thread_pool && eid_thread_pool_size(sim->thread_pool) == num_threads)
        return;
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
    bool nn_mode = sim->config.use_neural_brains;

    uint32_t neighbours[24];

    for (uint32_t i = start; i < end; ++i) {
        sim->hunt_target[i] = EIDOLON_INVALID_INDEX;
        if (!org->pool.alive[i])
            continue;

        float px = org->pos_x[i];
        float py = org->pos_y[i];
        float sense_r = org->sensory_radius[i];
        float my_mass = org->mass[i];
        float my_pref = org->genomes[i].genes[EID_GENE_FOOD_PREFERENCE];
        float my_det = org->genomes[i].genes[EID_GENE_DETRITIVORY];
        bool is_aquatic = (org->genomes[i].genes[EID_GENE_AQUATIC] >= 0.50f);

        /* Embryos stay stationary while hatching */
        if (org->life_stage[i] == (uint8_t)EID_STAGE_EMBRYO) {
            sim->next_pos_x[i] = px;
            sim->next_pos_y[i] = py;
            sim->next_vel_x[i] = 0.0f;
            sim->next_vel_y[i] = 0.0f;
            continue;
        }

        /* Thermal Performance Curve (with epigenetic acclimatization) + Habitat speed modulation */
        float local_temp = eid_world_sample_temperature(&sim->world, px, py);
        float eff_opt_temp =
            0.80f * org->genomes[i].genes[EID_GENE_OPTIMAL_TEMP] + 0.20f * org->acclimated_temp[i];
        float tpc = thermal_performance(local_temp, eff_opt_temp,
                                        org->genomes[i].genes[EID_GENE_TEMP_TOLERANCE]);
        bool in_water = eid_world_is_water(&sim->world, px, py);
        float habitat_mul = (is_aquatic == in_water) ? 1.0f : (is_aquatic ? 0.35f : 0.45f);
        float elder_mul = (org->life_stage[i] == (uint8_t)EID_STAGE_ELDER) ? 0.75f : 1.0f;

        float food = is_aquatic ? eid_world_sample_plankton(&sim->world, px, py)
                                : eid_world_sample_nutrient(&sim->world, px, py);
        eid_vec2_t food_grad = is_aquatic ? eid_world_plankton_gradient(&sim->world, px, py)
                                          : eid_world_nutrient_gradient(&sim->world, px, py);
        if (my_det >= 0.50f) {
            eid_vec2_t cg = eid_world_carrion_gradient(&sim->world, px, py);
            food_grad.x = food_grad.x * 0.35f + cg.x * 1.8f;
            food_grad.y = food_grad.y * 0.35f + cg.y * 1.8f;
        }
        eid_vec2_t alarm_grad = eid_world_alarm_gradient(&sim->world, px, py);
        float alarm_here = eid_world_sample_alarm(&sim->world, px, py);
        eid_vec2_t pher_grad = pheromones_on ? eid_world_pheromone_gradient(&sim->world, px, py)
                                             : eid_vec2_make(0.0f, 0.0f);

        org->sensed_food[i] = food;
        org->sensed_grad_x[i] = food_grad.x;
        org->sensed_grad_y[i] = food_grad.y;

        float threat_urgency = alarm_here * 0.5f;
        eid_vec2_t threat_dir = eid_vec2_make(-alarm_grad.x, -alarm_grad.y);
        float prey_opp = 0.0f;
        eid_vec2_t prey_dir = eid_vec2_make(0.0f, 0.0f);
        uint32_t best_prey = EIDOLON_INVALID_INDEX;
        eid_vec2_t herd_vec = eid_vec2_make(0.0f, 0.0f);
        uint32_t herd_count = 0U;

        float fwd_x = cosf(org->orientation[i]);
        float fwd_y = sinf(org->orientation[i]);

        if (sense_r > 1.0f) {
            uint32_t n_found = eid_spatial_grid_query_radius(&sim->spatial_grid, &sim->world, org,
                                                             px, py, sense_r, i, neighbours, 24U);
            float best_threat_d2 = sense_r * sense_r;
            float best_prey_d2 = sense_r * sense_r;

            for (uint32_t k = 0; k < n_found; ++k) {
                uint32_t j = neighbours[k];
                float other_mass = org->mass[j];
                float other_pref = org->genomes[j].genes[EID_GENE_FOOD_PREFERENCE];
                float other_camo = org->genomes[j].genes[EID_GENE_CAMOUFLAGE];
                eid_vec2_t delta = eid_world_delta(&sim->world, eid_vec2_make(px, py),
                                                   eid_vec2_make(org->pos_x[j], org->pos_y[j]));
                float d2 = delta.x * delta.x + delta.y * delta.y;
                float dist = sqrtf(d2 + 1e-6f);

                /* Herding / Schooling cohesion for social grazers */
                if (my_pref < 0.45f && org->species_id[j] == org->species_id[i] &&
                    org->genomes[i].genes[EID_GENE_SOCIAL_ATTRACTION] >= 0.35f) {
                    herd_vec.x += delta.x / dist;
                    herd_vec.y += delta.y / dist;
                    herd_count += 1U;
                }

                /* Threat: larger carnivore */
                if (predation_on && other_pref >= 0.50f && other_mass >= my_mass * 0.75f &&
                    d2 < best_threat_d2) {
                    best_threat_d2 = d2;
                    threat_urgency = 1.0f - (dist / sense_r);
                    threat_dir = eid_vec2_make(-delta.x / dist, -delta.y / dist);
                }

                /* Prey: evolved predator vision cone (FOV) + camouflage + vegetation refuge */
                float dot_fwd = (delta.x * fwd_x + delta.y * fwd_y) / dist;
                float fov_cos = cosf(org->genomes[i].genes[EID_GENE_FOV_ANGLE] * 3.14159265f);
                float n_cover =
                    clamp_f32(eid_world_sample_nutrient(&sim->world, org->pos_x[j], org->pos_y[j]) /
                                  ((sim->world.config.max_cell_nutrient > 1e-4f)
                                       ? sim->world.config.max_cell_nutrient
                                       : 1.0f),
                              0.0f, 1.0f);
                float detect_r = sense_r * (1.0f - 0.50f * other_camo) * (1.0f - 0.35f * n_cover);
                if (org->genomes[j].genes[EID_GENE_PARASITISM] >= 0.55f) {
                    detect_r *= 0.65f;
                }
                bool can_hunt = predation_on && (org->hunt_cooldown[i] <= 0.0f) &&
                                (org->gut_food[i] < 18.0f * org->body_size[i]);
                if (can_hunt && dot_fwd >= fov_cos && my_pref >= 0.50f &&
                    my_mass >= other_mass * 0.75f && org->species_id[j] != org->species_id[i] &&
                    d2 < best_prey_d2 && d2 <= detect_r * detect_r) {
                    best_prey_d2 = d2;
                    prey_opp = 1.0f - (dist / sense_r);
                    prey_dir = eid_vec2_make(delta.x / dist, delta.y / dist);
                    best_prey = j;
                }
            }
        }

        float max_e = (org->max_energy[i] > 1e-4f) ? org->max_energy[i] : 1.0f;
        float e_norm = clamp_f32(org->energy[i] / max_e, 0.0f, 1.0f);
        float food_grad_mag = sqrtf(food_grad.x * food_grad.x + food_grad.y * food_grad.y);
        float pher_grad_mag = sqrtf(pher_grad.x * pher_grad.x + pher_grad.y * pher_grad.y);

        float max_speed = org->genomes[i].genes[EID_GENE_MAX_SPEED] * tpc * habitat_mul *
                          elder_mul * (0.65f + 0.35f * org->growth_stage[i]);

        /* Circadian Sleep & Cold Torpor state evaluation */
        float act_phase = org->genomes[i].genes[EID_GENE_ACTIVITY_PHASE];
        uint8_t sstate = 0U;
        if (threat_urgency < 0.25f) {
            if (tpc < 0.28f) {
                sstate = 2U; /* Cold torpor */
            } else if ((act_phase > 0.65f && sim->world.current_light < 0.35f) ||
                       (act_phase < 0.35f && sim->world.current_light > 0.72f)) {
                sstate = 1U; /* Circadian sleep */
            }
        }
        org->sleep_state[i] = sstate;
        if (sstate > 0U) {
            org->behaviour[i] = (uint8_t)EID_EXT_REST;
            sim->next_pos_x[i] = px;
            sim->next_pos_y[i] = py;
            sim->next_vel_x[i] = org->vel_x[i] * 0.10f;
            sim->next_vel_y[i] = org->vel_y[i] * 0.10f;
            continue;
        }
        max_speed *= (1.0f - 0.25f * org->genomes[i].genes[EID_GENE_ARMOR]);
        float fin_size = org->genomes[i].genes[EID_GENE_FIN_SIZE];
        float segments = org->genomes[i].genes[EID_GENE_SEGMENTS];
        float morph_speed = (in_water ? (0.80f + 0.45f * fin_size) : (1.0f - 0.12f * fin_size)) *
                            (1.06f - 0.04f * segments);
        max_speed *= morph_speed;
        float max_accel =
            org->genomes[i].genes[EID_GENE_ACCELERATION] * tpc * (0.85f + 0.30f * fin_size);

        float target_speed = max_speed;
        float dir_x = cosf(org->orientation[i]);
        float dir_y = sinf(org->orientation[i]);

        if (nn_mode) {
            /* Evolved Recurrent Neural Brain controller */
            float nn_in[EID_NN_INPUTS] = {
                e_norm,
                clamp_f32(food / 20.0f, 0.0f, 1.0f),
                clamp_f32(food_grad.x * 2.0f, -1.0f, 1.0f),
                clamp_f32(food_grad.y * 2.0f, -1.0f, 1.0f),
                threat_dir.x * threat_urgency,
                threat_dir.y * threat_urgency,
                clamp_f32(eid_world_sample_pheromone(&sim->world, px, py), 0.0f, 1.0f),
                clamp_f32(eid_world_sample_toxicity(&sim->world, px, py), 0.0f, 1.0f)};
            float nn_out[EID_NN_OUTPUTS];
            eid_nn_forward_recurrent(&org->brains[i], nn_in, org->nn_hidden[i], nn_out);
            float mag = sqrtf(nn_out[0] * nn_out[0] + nn_out[1] * nn_out[1]);
            if (mag > 1e-4f) {
                dir_x = nn_out[0] / mag;
                dir_y = nn_out[1] / mag;
            }
            target_speed = max_speed * (0.25f + 0.75f * (0.5f + 0.5f * nn_out[2]));
            if (best_prey != EIDOLON_INVALID_INDEX && my_pref >= 0.50f) {
                sim->hunt_target[i] = best_prey;
            }
            org->behaviour[i] =
                (uint8_t)((best_prey != EIDOLON_INVALID_INDEX) ? EID_EXT_HUNT : EID_EXT_FORAGE);
        } else {
            eid_utility_inputs_t ui;
            ui.hunger = 1.0f - e_norm;
            ui.food_grad_mag = clamp_f32(food_grad_mag, 0.0f, 1.0f);
            ui.threat_urgency = threat_urgency;
            ui.prey_opportunity = prey_opp;
            ui.signal_strength = clamp_f32(pher_grad_mag * 8.0f, 0.0f, 1.0f);
            ui.ready_to_repro =
                (org->energy[i] >= org->genomes[i].genes[EID_GENE_REPRO_THRESHOLD] &&
                 org->growth_stage[i] >= 0.78f)
                    ? 1.0f
                    : 0.0f;

            eid_utility_scores_t us;
            eid_utility_evaluate(&org->genomes[i], &ui, &us);
            org->behaviour[i] = (uint8_t)us.selected;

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
                    if (herd_count > 0U) {
                        float hm = sqrtf(herd_vec.x * herd_vec.x + herd_vec.y * herd_vec.y + 1e-6f);
                        dir_x = dir_x * 0.78f + (herd_vec.x / hm) * 0.22f;
                        dir_y = dir_y * 0.78f + (herd_vec.y / hm) * 0.22f;
                    }
                    target_speed = max_speed * 0.85f;
                } else if (org->mem_food_val[i] > 0.25f) {
                    eid_vec2_t md =
                        eid_world_delta(&sim->world, eid_vec2_make(px, py),
                                        eid_vec2_make(org->mem_food_x[i], org->mem_food_y[i]));
                    float mm = sqrtf(md.x * md.x + md.y * md.y + 1e-6f);
                    dir_x = md.x / mm;
                    dir_y = md.y / mm;
                    target_speed = max_speed * 0.75f;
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
                if (org->mem_danger_val[i] > 0.30f) {
                    eid_vec2_t dd =
                        eid_world_delta(&sim->world, eid_vec2_make(px, py),
                                        eid_vec2_make(org->mem_danger_x[i], org->mem_danger_y[i]));
                    float d2 = dd.x * dd.x + dd.y * dd.y;
                    float avoid_r = sense_r * 1.4f;
                    if (d2 < avoid_r * avoid_r && d2 > 1e-4f) {
                        float dm = sqrtf(d2);
                        dir_x = -dd.x / dm;
                        dir_y = -dd.y / dm;
                        target_speed = max_speed * 0.80f;
                        break;
                    }
                }
                float ang =
                    org->orientation[i] + deterministic_wander_jitter(ctx->tick, org->id[i]);
                dir_x = cosf(ang);
                dir_y = sinf(ang);
                target_speed = max_speed * 0.70f;
                break;
            }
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
        if (in_water) {
            eid_vec2_t flow = eid_world_sample_flow(&sim->world, px, py);
            float drift = is_aquatic ? 1.8f : 4.0f;
            vx += flow.x * drift * dt;
            vy += flow.y * drift * dt;
        }
        float speed = sqrtf(vx * vx + vy * vy);
        if (speed > max_speed && speed > 1e-6f) {
            float scale = max_speed / speed;
            vx *= scale;
            vy *= scale;
        }

        eid_vec2_t pos = eid_vec2_make(px + vx * dt, py + vy * dt);
        eid_vec2_t vel = eid_vec2_make(vx, vy);
        eid_world_apply_boundary(&sim->world, &pos, &vel);

        /* Mountain ridges act as impassable geographic barriers */
        if (eid_world_is_mountain(&sim->world, pos.x, pos.y)) {
            pos = eid_vec2_make(px, py);
            vel.x = -vel.x * 0.5f;
            vel.y = -vel.y * 0.5f;
        }

        sim->next_pos_x[i] = pos.x;
        sim->next_pos_y[i] = pos.y;
        sim->next_vel_x[i] = vel.x;
        sim->next_vel_y[i] = vel.y;
    }
}

static void commit_movement(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i])
            continue;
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
        if (!org->pool.alive[i])
            continue;

        float size = org->body_size[i];
        float mass = org->mass[i];
        float vx = org->vel_x[i];
        float vy = org->vel_y[i];
        float speed = sqrtf(vx * vx + vy * vy);
        float food_pref = org->genomes[i].genes[EID_GENE_FOOD_PREFERENCE];
        float detrit = org->genomes[i].genes[EID_GENE_DETRITIVORY];

        /* 1. Strict Trophic Grazing: aquatic eat plankton; terrestrial eat plants; carnivores
         * cannot graze. */
        bool is_aquatic = (org->genomes[i].genes[EID_GENE_AQUATIC] >= 0.50f);
        float graze_eff =
            (food_pref >= 0.65f) ? 0.0f : clamp_f32(1.0f - (food_pref / 0.65f), 0.0f, 1.0f);
        if (graze_eff > 0.0f && org->life_stage[i] != (uint8_t)EID_STAGE_EMBRYO) {
            float requested = m->consumption_rate * size * graze_eff * dt;
            float consumed = is_aquatic ? eid_world_consume_plankton(&sim->world, org->pos_x[i],
                                                                     org->pos_y[i], requested)
                                        : eid_world_consume_nutrient(&sim->world, org->pos_x[i],
                                                                     org->pos_y[i], requested);
            org->gut_food[i] += consumed;
            org->lifetime_food[i] += consumed;

            if (!is_aquatic) {
                float fruit_req = requested * 0.65f;
                float fruit_taken =
                    eid_world_consume_fruits(&sim->world, org->pos_x[i], org->pos_y[i], fruit_req);
                if (fruit_taken > 0.0f) {
                    org->gut_food[i] += fruit_taken * 1.35f;
                    org->lifetime_food[i] += fruit_taken;
                    eid_world_deposit_seed(&sim->world, org->pos_x[i] + vx * 0.5f,
                                           org->pos_y[i] + vy * 0.5f, fruit_taken * 0.18f);
                }
                if (size >= 0.85f || org->genomes[i].genes[EID_GENE_TOXICITY_RESISTANCE] >= 0.35f) {
                    float shrub_taken = eid_world_consume_shrubs(&sim->world, org->pos_x[i],
                                                                 org->pos_y[i], requested * 0.45f);
                    org->gut_food[i] += shrub_taken * 0.85f;
                    org->lifetime_food[i] += shrub_taken;
                }
            }
        }

        /* 2. Detritivory: scavengers feed on decaying carrion! */
        if (detrit >= 0.30f) {
            float req_c = m->consumption_rate * size * detrit * 1.35f * dt;
            float taken_c =
                eid_world_consume_carrion(&sim->world, org->pos_x[i], org->pos_y[i], req_c);
            org->gut_food[i] += taken_c * 1.25f;
            org->lifetime_food[i] += taken_c;
        }

        /* 3. Predation attempt when hunting and within contact range. */
        if (predation_on && sim->hunt_target[i] != EIDOLON_INVALID_INDEX) {
            uint32_t target = sim->hunt_target[i];
            if (target < org->high_water && org->pool.alive[target]) {
                eid_vec2_t d =
                    eid_world_delta(&sim->world, eid_vec2_make(org->pos_x[i], org->pos_y[i]),
                                    eid_vec2_make(org->pos_x[target], org->pos_y[target]));
                float attack_range = 4.5f + (size + org->body_size[target]) * 2.0f;
                if (d.x * d.x + d.y * d.y <= attack_range * attack_range) {
                    if (eid_ecology_resolve_predation(sim, i, target, dt)) {
                        sim->stats.deaths_predation += 1ULL;
                        sim->stats.total_deaths += 1ULL;
                    }
                }
            }
        }

        /* 3b. Mutualistic Symbiosis (cleaners cure host pathogens, boost flora, share energy) */
        float sym_gene = org->genomes[i].genes[EID_GENE_SYMBIOSIS];
        float par_gene = org->genomes[i].genes[EID_GENE_PARASITISM];
        if (sym_gene >= 0.55f) {
            uint32_t peers[8];
            uint32_t np =
                eid_spatial_grid_query_radius(&sim->spatial_grid, &sim->world, org, org->pos_x[i],
                                              org->pos_y[i], 16.0f, i, peers, 8U);
            for (uint32_t k = 0; k < np; ++k) {
                uint32_t h = peers[k];
                if (org->species_id[h] == org->species_id[i])
                    continue;
                if (org->genomes[h].genes[EID_GENE_SYMBIOSIS] >= 0.50f)
                    continue;
                if (org->energy[h] > 20.0f) {
                    if (org->infected[h]) {
                        org->infection_timer[h] -= 3.5f * dt;
                    }
                    org->health[h] = clamp_f32(org->health[h] + 0.14f * dt, 0.0f, 1.0f);
                    float pay = 0.55f * dt;
                    org->energy[h] -= pay;
                    org->energy[i] += pay * 0.92f + (org->infected[h] ? 0.35f * dt : 0.0f);
                    eid_world_deposit_nutrient(&sim->world, org->pos_x[i], org->pos_y[i],
                                               0.06f * dt);
                    eid_world_deposit_seed(&sim->world, org->pos_x[i], org->pos_y[i], 0.12f * dt);
                    sim->stats.symbiosis_events += 1ULL;
                    eid_food_web_record(&sim->food_web, org->species_id[i], org->species_id[h],
                                        EID_REL_SYMBIOSIS, org->pos_x[i], org->pos_y[i],
                                        org->pos_x[h], org->pos_y[h]);
                    break;
                }
            }
        }

        /* 3c. Macro-Parasitism (non-lethal energy siphoning from larger hosts) */
        if (par_gene >= 0.55f && food_pref < 0.50f) {
            uint32_t peers[8];
            uint32_t np =
                eid_spatial_grid_query_radius(&sim->spatial_grid, &sim->world, org, org->pos_x[i],
                                              org->pos_y[i], 12.0f, i, peers, 8U);
            for (uint32_t k = 0; k < np; ++k) {
                uint32_t h = peers[k];
                if (org->species_id[h] == org->species_id[i])
                    continue;
                if (org->mass[h] > mass * 0.90f && org->energy[h] > 18.0f) {
                    float host_armor = org->genomes[h].genes[EID_GENE_ARMOR];
                    float drain = (1.60f - 0.80f * host_armor) * dt;
                    if (drain > 0.0f) {
                        org->energy[h] -= drain;
                        org->energy[i] += drain * 0.85f;
                        org->health[h] -= 0.015f * dt;
                        sim->stats.parasitism_events += 1ULL;
                        eid_food_web_record(&sim->food_web, org->species_id[i], org->species_id[h],
                                            EID_REL_PARASITISM, org->pos_x[i], org->pos_y[i],
                                            org->pos_x[h], org->pos_y[h]);
                    }
                    break;
                }
            }
        }

        /* 4. Gut digestion -> assimilates biomass into usable ATP energy over time. */
        float energy_gain = 0.0f;
        if (org->gut_food[i] > 1e-5f) {
            float max_digest = 2.8f * size * dt;
            float digested = (org->gut_food[i] < max_digest) ? org->gut_food[i] : max_digest;
            org->gut_food[i] -= digested;
            energy_gain = digested * m->nutrient_energy_gain;
        }

        /* 4b. Spatial memory decay, experience recording & deterministic cultural social learning
         */
        float mem_decay = expf(-0.015f * dt);
        org->mem_food_val[i] *= mem_decay;
        org->mem_danger_val[i] *= mem_decay;
        if (energy_gain > 1.2f * dt && org->sensed_food[i] > 1.0f) {
            float f_str = clamp_f32(org->sensed_food[i] / 12.0f, 0.25f, 1.0f);
            if (f_str >= org->mem_food_val[i]) {
                org->mem_food_x[i] = org->pos_x[i];
                org->mem_food_y[i] = org->pos_y[i];
                org->mem_food_val[i] = f_str;
            }
        }
        if (org->behaviour[i] == (uint8_t)EID_EXT_FLEE) {
            org->mem_danger_x[i] = org->pos_x[i];
            org->mem_danger_y[i] = org->pos_y[i];
            org->mem_danger_val[i] = 0.90f;
        }
        if (org->genomes[i].genes[EID_GENE_SOCIAL_ATTRACTION] >= 0.35f &&
            org->life_stage[i] != (uint8_t)EID_STAGE_EMBRYO) {
            uint32_t peers[8];
            uint32_t np =
                eid_spatial_grid_query_radius(&sim->spatial_grid, &sim->world, org, org->pos_x[i],
                                              org->pos_y[i], 20.0f, i, peers, 8U);
            for (uint32_t k = 0; k < np; ++k) {
                uint32_t j = peers[k];
                if (org->species_id[j] != org->species_id[i])
                    continue;
                if (org->mem_food_val[j] > org->mem_food_val[i] * 1.15f) {
                    org->mem_food_x[i] = org->mem_food_x[j];
                    org->mem_food_y[i] = org->mem_food_y[j];
                    org->mem_food_val[i] = org->mem_food_val[j] * 0.90f;
                }
                if (org->mem_danger_val[j] > org->mem_danger_val[i] * 1.15f) {
                    org->mem_danger_x[i] = org->mem_danger_x[j];
                    org->mem_danger_y[i] = org->mem_danger_y[j];
                    org->mem_danger_val[i] = org->mem_danger_val[j] * 0.90f;
                }
            }
        }

        /* 5. Chemical & Alarm pheromone signalling */
        if (pheromones_on && org->behaviour[i] == (uint8_t)EID_EXT_FORAGE) {
            float sig = org->genomes[i].genes[EID_GENE_CHEM_SIGNALLING] * 0.25f * dt;
            eid_world_deposit_pheromone(&sim->world, org->pos_x[i], org->pos_y[i], sig);
        }
        if (pheromones_on && org->behaviour[i] == (uint8_t)EID_EXT_FLEE) {
            eid_world_deposit_alarm(&sim->world, org->pos_x[i], org->pos_y[i], 0.45f * dt);
        }

        /* 5b. Parental Care: nursing adults feed nearby juvenile offspring */
        if (org->life_stage[i] == (uint8_t)EID_STAGE_ADULT &&
            org->genomes[i].genes[EID_GENE_PARENTAL_CARE] >= 0.40f &&
            org->energy[i] > org->max_energy[i] * 0.65f) {
            uint32_t kids[8];
            uint32_t nk =
                eid_spatial_grid_query_radius(&sim->spatial_grid, &sim->world, org, org->pos_x[i],
                                              org->pos_y[i], 18.0f, i, kids, 8U);
            for (uint32_t k = 0; k < nk; ++k) {
                uint32_t ci = kids[k];
                if (org->life_stage[ci] <= (uint8_t)EID_STAGE_JUVENILE &&
                    (org->parent_id[ci] == org->id[i] || org->parent_b_id[ci] == org->id[i])) {
                    float gift = 2.2f * dt;
                    org->energy[i] -= gift;
                    org->energy[ci] += gift;
                    break;
                }
            }
        }

        /* 6. Environmental stress: toxicity + severe thermal stress */
        float local_tox = eid_world_sample_toxicity(&sim->world, org->pos_x[i], org->pos_y[i]);
        if (local_tox > 0.02f) {
            float resist = org->genomes[i].genes[EID_GENE_TOXICITY_RESISTANCE];
            org->health[i] -= local_tox * (1.0f - 0.85f * resist) * 0.45f * dt;
        }

        float local_temp = eid_world_sample_temperature(&sim->world, org->pos_x[i], org->pos_y[i]);
        /* Phenotypic Plasticity: thermal acclimatization + Daphnia-style inducible defense */
        org->acclimated_temp[i] += (local_temp - org->acclimated_temp[i]) * 0.015f * dt;
        float alarm_val = eid_world_sample_alarm(&sim->world, org->pos_x[i], org->pos_y[i]);
        if (alarm_val > 0.05f || org->behaviour[i] == (uint8_t)EID_EXT_FLEE) {
            org->induced_armor[i] = clamp_f32(org->induced_armor[i] + 0.06f * dt, 0.0f, 0.25f);
        } else {
            org->induced_armor[i] = clamp_f32(org->induced_armor[i] - 0.012f * dt, 0.0f, 0.25f);
        }

        float eff_opt_temp =
            0.80f * org->genomes[i].genes[EID_GENE_OPTIMAL_TEMP] + 0.20f * org->acclimated_temp[i];
        float tpc = thermal_performance(local_temp, eff_opt_temp,
                                        org->genomes[i].genes[EID_GENE_TEMP_TOLERANCE]);
        if (tpc < 0.30f) {
            float cold_dmg = (0.30f - tpc) * 0.35f * dt;
            if (org->sleep_state[i] == 2U)
                cold_dmg *= 0.50f;
            org->health[i] -= cold_dmg;
        } else if (local_tox <= 0.02f && !org->infected[i] && org->health[i] < 1.0f) {
            org->health[i] = clamp_f32(org->health[i] + 0.05f * dt, 0.0f, 1.0f);
        }

        /* 7. Metabolic budget (Lindeman trophic tax + Beddington-DeAngelis predator interference) +
         * 4-Stage Lifecycle */
        float trophic_tax = (food_pref >= 0.55f) ? 1.25f : 1.0f;
        float interference = (food_pref >= 0.55f && sim->stats.predator_count > 90U)
                                 ? (0.0080f * (float)(sim->stats.predator_count - 90U))
                                 : 0.0f;
        float venom_cost = 0.08f * org->genomes[i].genes[EID_GENE_VENOM];
        float morph_cost = 0.04f * (org->genomes[i].genes[EID_GENE_SEGMENTS] - 1.0f) +
                           0.03f * org->genomes[i].genes[EID_GENE_FIN_SIZE];
        float nn_cost = sim->config.use_neural_brains
                            ? (0.0025f * (float)org->brains[i].active_synapses)
                            : 0.0f;
        float sleep_mul =
            (org->sleep_state[i] == 2U) ? 0.28f : ((org->sleep_state[i] == 1U) ? 0.45f : 1.0f);
        float basal_cost = (org->metabolic_rate[i] * trophic_tax * sleep_mul + venom_cost +
                            morph_cost + nn_cost + interference) *
                           dt;
        float move_cost =
            m->movement_coeff * powf(mass, m->mass_exponent) * powf(speed, m->speed_exponent) * dt;
        float sense_cost = m->sensory_coeff * org->sensory_radius[i] *
                           (0.55f + 0.45f * org->genomes[i].genes[EID_GENE_FOV_ANGLE]) * dt;

        float next_energy = org->energy[i] + energy_gain - (basal_cost + move_cost + sense_cost);

        /* Juveniles invest surplus energy into growing toward adult body_size! */
        if (org->growth_stage[i] < 1.0f && next_energy > org->max_energy[i] * 0.40f) {
            float g_rate = org->genomes[i].genes[EID_GENE_GROWTH_RATE];
            float dg = g_rate * 0.08f * dt;
            float grow_cost = dg * 35.0f;
            if (next_energy > grow_cost + 10.0f) {
                next_energy -= grow_cost;
                org->growth_stage[i] = clamp_f32(org->growth_stage[i] + dg, 0.35f, 1.0f);
                eid_organism_refresh_physiology(org, i);
            }
        }

        if (next_energy > org->max_energy[i])
            next_energy = org->max_energy[i];
        org->energy[i] = next_energy;
        org->age[i] += dt;

        /* Update 4-Stage Biological Lifecycle */
        float lifespan = org->genomes[i].genes[EID_GENE_LIFESPAN];
        if (org->age[i] < 1.5f && org->generation[i] > 0U) {
            org->life_stage[i] = (uint8_t)EID_STAGE_EMBRYO;
        } else if (org->growth_stage[i] < 0.75f) {
            org->life_stage[i] = (uint8_t)EID_STAGE_JUVENILE;
        } else if (org->age[i] >= lifespan * 0.78f) {
            org->life_stage[i] = (uint8_t)EID_STAGE_ELDER;
        } else {
            org->life_stage[i] = (uint8_t)EID_STAGE_ADULT;
        }
        if (org->repro_cooldown[i] > 0.0f) {
            org->repro_cooldown[i] -= dt;
            if (org->repro_cooldown[i] < 0.0f)
                org->repro_cooldown[i] = 0.0f;
        }
        if (org->hunt_cooldown[i] > 0.0f) {
            org->hunt_cooldown[i] -= dt;
            if (org->hunt_cooldown[i] < 0.0f)
                org->hunt_cooldown[i] = 0.0f;
        }
    }
}

/**
 * Red Queen Pathogen Dynamics (Kill-the-Winner):
 * Genotype-specific pathogens spread through dense clusters of similar immunity_locus,
 * preventing any single monoculture from dominating the ecosystem.
 */
static void phase_pathogens(eid_simulation_t* sim, float dt) {
    if (!sim->config.pathogens_enabled)
        return;
    eid_organism_store_t* org = &sim->organisms;
    if (org->pool.alive_count < 40U)
        return;

    /* Periodic sporadic pathogen emergence targeting a random living host's genotype */
    if ((sim->timestep.tick % 80ULL) == 40ULL && org->pool.alive_count > 80U) {
        uint32_t probe = eid_rng_bounded_u32(&sim->rng.events, org->high_water);
        if (org->pool.alive[probe] && !org->infected[probe]) {
            org->infected[probe] = 1U;
            org->pathogen_antigen[probe] = org->genomes[probe].genes[EID_GENE_IMMUNITY_LOCUS];
            org->infection_timer[probe] = 14.0f;
        }
    }

    uint32_t neighbours[12];
    for (uint32_t i = 0; i < org->high_water; ++i) {
        if (!org->pool.alive[i] || !org->infected[i])
            continue;

        float antigen = org->pathogen_antigen[i];
        org->health[i] -= 0.055f * dt;
        org->energy[i] -= 0.90f * dt;
        org->infection_timer[i] -= dt;

        /* Transmit to genetically susceptible nearby hosts */
        uint32_t n_found =
            eid_spatial_grid_query_radius(&sim->spatial_grid, &sim->world, org, org->pos_x[i],
                                          org->pos_y[i], 14.0f, i, neighbours, 12U);
        for (uint32_t k = 0; k < n_found; ++k) {
            uint32_t j = neighbours[k];
            if (org->infected[j])
                continue;
            float host_mhc = org->genomes[j].genes[EID_GENE_IMMUNITY_LOCUS];
            float mem_diff = fabsf(org->immune_memory[j] - antigen);
            if (org->immune_memory[j] >= 0.0f && mem_diff < 0.16f)
                continue; /* Acquired immunity */
            if (fabsf(host_mhc - antigen) < 0.22f &&
                eid_rng_float01(&sim->rng.events) < 0.20f * dt) {
                org->infected[j] = 1U;
                org->pathogen_antigen[j] = antigen;
                org->infection_timer[j] = 14.0f;
            }
        }

        if (org->infection_timer[i] <= 0.0f) {
            org->infected[i] = 0U;
            org->immune_memory[i] = antigen;
        }
    }
}

static uint32_t phase_reproduction(eid_simulation_t* sim) {
    eid_organism_store_t* org = &sim->organisms;
    uint32_t queue_len = 0U;

    uint32_t limit = org->high_water;
    for (uint32_t i = 0; i < limit; ++i) {
        if (!org->pool.alive[i])
            continue;
        float threshold = org->genomes[i].genes[EID_GENE_REPRO_THRESHOLD];
        if (org->energy[i] >= threshold && org->life_stage[i] == (uint8_t)EID_STAGE_ADULT &&
            org->repro_cooldown[i] <= 0.0f && org->age[i] >= 2.0f && org->health[i] > 0.35f) {
            if (queue_len < sim->repro_queue_capacity) {
                sim->repro_queue[queue_len++] = i;
            }
        }
    }

    uint32_t births = 0U;
    float cost_frac = sim->config.metabolism.repro_energy_cost;
    float compat_thresh = sim->config.speciation_threshold;
    uint32_t mates[16];

    for (uint32_t q = 0; q < queue_len; ++q) {
        if (org->pool.alive_count >= org->capacity)
            break;
        uint32_t pi = sim->repro_queue[q];
        if (!org->pool.alive[pi])
            continue;

        float parent_e = org->energy[pi];
        float threshold = org->genomes[pi].genes[EID_GENE_REPRO_THRESHOLD];
        if (parent_e < threshold || org->repro_cooldown[pi] > 0.0f)
            continue;

        /* Attempt biological sexual reproduction with a genetically compatible nearby mate! */
        uint32_t mate_idx = EIDOLON_INVALID_INDEX;
        if (sim->config.sexual_reproduction) {
            uint32_t n_m = eid_spatial_grid_query_radius(
                &sim->spatial_grid, &sim->world, org, org->pos_x[pi], org->pos_y[pi],
                org->sensory_radius[pi] * 0.75f, pi, mates, 16U);
            for (uint32_t k = 0; k < n_m; ++k) {
                uint32_t mi = mates[k];
                if (org->growth_stage[mi] >= 0.78f &&
                    org->energy[mi] >= org->genomes[mi].genes[EID_GENE_REPRO_THRESHOLD] * 0.65f &&
                    org->repro_cooldown[mi] <= 0.0f &&
                    eid_genome_distance(&org->genomes[pi], &org->genomes[mi]) <= compat_thresh) {
                    mate_idx = mi;
                    break;
                }
            }
            /* If no compatible mate is nearby, allow facultative asexual fallback only at surplus
             * energy. */
            if (mate_idx == EIDOLON_INVALID_INDEX && parent_e < threshold * 1.15f) {
                continue;
            }
        }

        eid_diploid_genome_t child_dip;
        eid_genome_t child_pheno;
        eid_neural_net_t child_brain;
        uint32_t muts = 0U;
        float child_e = 0.0f;
        uint64_t parent_b_id = 0ULL;
        uint32_t child_gen = org->generation[pi] + 1U;

        if (mate_idx != EIDOLON_INVALID_INDEX) {
            /* Sexual diploid reproduction! */
            float contrib_a = parent_e * 0.35f;
            float contrib_b = org->energy[mate_idx] * 0.30f;
            org->energy[pi] -= contrib_a;
            org->energy[mate_idx] -= contrib_b;
            org->offspring_count[pi] += 1U;
            org->offspring_count[mate_idx] += 1U;
            org->repro_cooldown[pi] = 3.0f;
            org->repro_cooldown[mate_idx] = 3.0f;
            child_e = (contrib_a + contrib_b) * (1.0f - cost_frac);
            parent_b_id = org->id[mate_idx];
            if (org->generation[mate_idx] + 1U > child_gen) {
                child_gen = org->generation[mate_idx] + 1U;
            }

            muts = eid_diploid_reproduce(&org->diploids[pi], &org->diploids[mate_idx], &child_dip,
                                         &sim->config.mutation, sim->config.mutation_enabled,
                                         &sim->rng.mutation);
            eid_diploid_express(&child_dip, &child_pheno);

            eid_nn_crossover(&org->brains[pi], &org->brains[mate_idx], &child_brain,
                             &sim->rng.mutation);
            if (sim->config.mutation_enabled) {
                eid_nn_mutate(&child_brain, 0.08f, 0.12f, &sim->rng.mutation);
            }
            sim->stats.sexual_births += 1ULL;
        } else {
            /* Asexual / facultative parthenogenesis */
            float usable = parent_e * (1.0f - cost_frac);
            child_e = usable * 0.48f;
            org->energy[pi] = usable - child_e;
            org->offspring_count[pi] += 1U;
            org->repro_cooldown[pi] = 3.5f;

            child_dip = org->diploids[pi];
            if (sim->config.mutation_enabled) {
                muts += eid_genome_mutate(&child_dip.allele_a, &sim->config.mutation,
                                          &sim->rng.mutation);
                muts += eid_genome_mutate(&child_dip.allele_b, &sim->config.mutation,
                                          &sim->rng.mutation);
            }
            eid_diploid_express(&child_dip, &child_pheno);

            child_brain = org->brains[pi];
            if (sim->config.mutation_enabled) {
                eid_nn_mutate(&child_brain, 0.08f, 0.12f, &sim->rng.mutation);
            }
        }

        sim->stats.total_mutations += (uint64_t)muts;
        org->behaviour[pi] = (uint8_t)EID_EXT_REPRODUCE;

        uint32_t child_species = eid_species_classify(&sim->species, &child_pheno,
                                                      org->species_id[pi], sim->timestep.tick);

        float angle = eid_rng_range_f32(&sim->rng.reproduction, 0.0f, EID_TWO_PI);
        float offset = 2.0f + org->body_size[pi];
        eid_vec2_t child_pos = eid_vec2_make(org->pos_x[pi] + cosf(angle) * offset,
                                             org->pos_y[pi] + sinf(angle) * offset);
        eid_vec2_t child_vel =
            eid_vec2_make(cosf(angle) * child_pheno.genes[EID_GENE_MAX_SPEED] * 0.3f,
                          sinf(angle) * child_pheno.genes[EID_GENE_MAX_SPEED] * 0.3f);
        eid_world_apply_boundary(&sim->world, &child_pos, &child_vel);

        eid_spawn_params_t sp;
        memset(&sp, 0, sizeof(sp));
        sp.parent_id = org->id[pi];
        sp.parent_b_id = parent_b_id;
        sp.species_id = child_species;
        sp.generation = child_gen;
        sp.birth_tick = sim->timestep.tick;
        sp.position = child_pos;
        sp.velocity = child_vel;
        sp.initial_energy = child_e;
        sp.initial_growth = 0.45f; /* Born as a juvenile! */
        sp.genome = &child_pheno;
        sp.diploid = &child_dip;
        sp.brain = &child_brain;

        eid_handle_t ch = eid_organism_spawn(org, &sp);
        if (ch.index != EIDOLON_INVALID_INDEX) {
            float pcare = org->genomes[pi].genes[EID_GENE_PARENTAL_CARE];
            if (pcare >= 0.35f) {
                org->mem_food_x[ch.index] = org->mem_food_x[pi];
                org->mem_food_y[ch.index] = org->mem_food_y[pi];
                org->mem_food_val[ch.index] = org->mem_food_val[pi] * pcare;
                org->mem_danger_x[ch.index] = org->mem_danger_x[pi];
                org->mem_danger_y[ch.index] = org->mem_danger_y[pi];
                org->mem_danger_val[ch.index] = org->mem_danger_val[pi] * pcare;
            }
            eid_lineage_record_birth(&sim->lineage, org->id[ch.index], sp.parent_id, sp.parent_b_id,
                                     child_species, child_gen, sim->timestep.tick, &child_pheno,
                                     &org->genomes[pi]);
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
        if (!org->pool.alive[i])
            continue;

        bool starved = (org->energy[i] <= 0.0f);
        bool health_dead = (org->health[i] <= 0.0f);
        bool too_old = (org->age[i] >= org->genomes[i].genes[EID_GENE_LIFESPAN]);

        if (!starved && !health_dead && !too_old)
            continue;

        eid_death_cause_t cause = EID_DEATH_AGE;
        if (health_dead) {
            if (org->infected[i]) {
                sim->stats.deaths_disease += 1ULL;
                cause = EID_DEATH_DISEASE;
            } else {
                sim->stats.deaths_toxicity += 1ULL;
                cause = EID_DEATH_TOXICITY;
            }
        } else if (starved) {
            sim->stats.deaths_starvation += 1ULL;
            cause = EID_DEATH_STARVATION;
        } else {
            sim->stats.deaths_age += 1ULL;
        }
        eid_lineage_record_death(&sim->lineage, org->id[i], sim->timestep.tick, cause);

        if (sim->config.recycling_enabled) {
            float biomass = org->mass[i] * 2.5f;
            float remaining_e = (org->energy[i] > 0.0f) ? org->energy[i] : 0.0f;
            float recycled = (biomass + remaining_e * inv_gain) * recycle;
            /* Dead organisms leave carrion for scavengers + immediate mineral pulse */
            eid_world_deposit_carrion(&sim->world, org->pos_x[i], org->pos_y[i], recycled * 0.70f);
            eid_world_deposit_nutrient(&sim->world, org->pos_x[i], org->pos_y[i], recycled * 0.30f);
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
    if (!sim || sim->paused)
        return;

    float dt = (float)sim->timestep.fixed_dt;

    /* 0. Begin tick: decay food web edges & clear transient spatial arcs; update climate. */
    eid_food_web_begin_tick(&sim->food_web);
    if (sim->config.seasons_enabled) {
        eid_world_update_climate(&sim->world, sim->timestep.elapsed_time);
    }

    /* 1. Environmental fields (nutrients + toxicity + pheromones + carrion mineralization). */
    if (!sim->config.gpu_compute_fields) {
        eid_world_diffuse_nutrients(&sim->world, dt);
    }
    eid_world_regenerate_nutrients_parallel(&sim->world, dt, sim->thread_pool);
    eid_world_update_secondary_fields(&sim->world, dt);

    /* 2. Rebuild spatial partitioning index for O(1) local neighbour queries. */
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);

    /* 3. Sensing, Utility AI / Recurrent NN, and movement integration (race-free parallelizable).
     */
    sense_move_ctx_t ctx = {sim, dt, sim->timestep.tick};
    eid_thread_pool_parallel_for(sim->thread_pool, sim->organisms.high_water, 64U,
                                 sense_and_move_range, &ctx);
    commit_movement(sim);

    /* 4. Grazing, detritivory, predation, gut digestion, pheromones, thermal/tox stress, growth. */
    phase_interact_and_metabolize(sim, dt);

    /* 5. Red Queen pathogen transmission & immunity. */
    phase_pathogens(sim, dt);

    /* 6. Sexual diploid reproduction, mutation, and emergent speciation. */
    sim->stats.ticks_births = phase_reproduction(sim);

    /* 7. Ageing, mortality, and carrion/nutrient recycling. */
    sim->stats.ticks_deaths = phase_deaths_and_recycling(sim);

    /* 7. Atmospheric O2 / CO2 biogeochemical coupling */
    {
        float photo = (float)(sim->world.total_nutrients + sim->world.total_plankton) * 1e-7f *
                      sim->world.current_light;
        float resp = (float)sim->organisms.pool.alive_count * 2.5e-6f;
        sim->world.oxygen = clamp_f32(sim->world.oxygen + (photo - resp) * dt +
                                          (0.21f - sim->world.oxygen) * 0.002f * dt,
                                      0.12f, 0.30f);
        sim->world.co2 =
            clamp_f32(sim->world.co2 + (resp - photo) * dt + (0.04f - sim->world.co2) * 0.003f * dt,
                      0.015f, 0.09f);
    }

    /* 8. Commit tick & collect live analytics. */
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
