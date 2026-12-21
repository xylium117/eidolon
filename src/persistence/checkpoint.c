#include "eidolon/persistence/checkpoint.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct eid_checkpoint_header {
    uint32_t magic;
    uint32_t version;
    uint32_t gene_count;
    uint32_t cell_count;
    uint32_t high_water;
    uint32_t alive_count;
    uint64_t tick;
    uint64_t state_hash;
} eid_checkpoint_header_t;

static bool write_all(FILE* f, const void* ptr, size_t size, size_t count) {
    if (count == 0U)
        return true;
    return fwrite(ptr, size, count, f) == count;
}

static bool read_all(FILE* f, void* ptr, size_t size, size_t count) {
    if (count == 0U)
        return true;
    return fread(ptr, size, count, f) == count;
}

eid_status_t eid_checkpoint_save(const eid_simulation_t* sim, const char* path) {
    if (!sim || !path)
        return EID_ERR_INVALID_ARG;
    FILE* f = fopen(path, "wb");
    if (!f)
        return EID_ERR_IO;

    eid_checkpoint_header_t hdr;
    hdr.magic = EIDOLON_CHECKPOINT_MAGIC;
    hdr.version = 11U;
    hdr.gene_count = EID_GENE_COUNT;
    hdr.cell_count = sim->world.cell_count;
    hdr.high_water = sim->organisms.high_water;
    hdr.alive_count = sim->organisms.pool.alive_count;
    hdr.tick = sim->timestep.tick;
    hdr.state_hash = eid_simulation_state_hash(sim);

    bool ok = true;
    ok = ok && write_all(f, &hdr, sizeof(hdr), 1);
    ok = ok && write_all(f, &sim->config, sizeof(sim->config), 1);
    ok = ok && write_all(f, &sim->rng, sizeof(sim->rng), 1);
    ok = ok && write_all(f, &sim->timestep, sizeof(sim->timestep), 1);
    ok = ok && write_all(f, &sim->stats, sizeof(sim->stats), 1);
    ok = ok && write_all(f, sim->world.nutrients, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.temperature, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.toxicity, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.pheromone, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.carrion, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.plankton, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.alarm_pheromone, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.elevation, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.moisture, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.microbes, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.shrubs, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, sim->world.fruits, sizeof(float), hdr.cell_count);
    ok = ok && write_all(f, &sim->world.storm_x, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.storm_y, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.storm_radius, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.epoch_temp_offset, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.sea_level, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.volcanic_activity, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.epoch_index, sizeof(uint32_t), 1);
    ok = ok && write_all(f, &sim->world.oxygen, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.co2, sizeof(float), 1);
    ok = ok && write_all(f, &sim->world.rainfall, sizeof(float), 1);

    ok = ok && write_all(f, &sim->species.count, sizeof(uint32_t), 1);
    ok = ok && write_all(f, &sim->species.active_count, sizeof(uint32_t), 1);
    ok = ok && write_all(f, &sim->species.next_species_id, sizeof(uint32_t), 1);
    ok = ok && write_all(f, sim->species.records, sizeof(eid_species_record_t), sim->species.count);

    const eid_organism_store_t* o = &sim->organisms;
    ok = ok && write_all(f, &o->next_id, sizeof(o->next_id), 1);
    ok = ok && write_all(f, o->pool.generations, sizeof(uint32_t), o->capacity);
    ok = ok && write_all(f, o->pool.alive, sizeof(uint8_t), o->capacity);
    ok = ok && write_all(f, o->pool.free_list, sizeof(uint32_t), o->capacity);
    ok = ok && write_all(f, &o->pool.free_count, sizeof(o->pool.free_count), 1);

    uint32_t hw = hdr.high_water;
    ok = ok && write_all(f, o->id, sizeof(uint64_t), hw);
    ok = ok && write_all(f, o->parent_id, sizeof(uint64_t), hw);
    ok = ok && write_all(f, o->parent_b_id, sizeof(uint64_t), hw);
    ok = ok && write_all(f, o->species_id, sizeof(uint32_t), hw);
    ok = ok && write_all(f, o->generation, sizeof(uint32_t), hw);
    ok = ok && write_all(f, o->birth_tick, sizeof(uint64_t), hw);
    ok = ok && write_all(f, o->pos_x, sizeof(float), hw);
    ok = ok && write_all(f, o->pos_y, sizeof(float), hw);
    ok = ok && write_all(f, o->vel_x, sizeof(float), hw);
    ok = ok && write_all(f, o->vel_y, sizeof(float), hw);
    ok = ok && write_all(f, o->orientation, sizeof(float), hw);
    ok = ok && write_all(f, o->age, sizeof(float), hw);
    ok = ok && write_all(f, o->energy, sizeof(float), hw);
    ok = ok && write_all(f, o->gut_food, sizeof(float), hw);
    ok = ok && write_all(f, o->health, sizeof(float), hw);
    ok = ok && write_all(f, o->body_size, sizeof(float), hw);
    ok = ok && write_all(f, o->growth_stage, sizeof(float), hw);
    ok = ok && write_all(f, o->mass, sizeof(float), hw);
    ok = ok && write_all(f, o->max_energy, sizeof(float), hw);
    ok = ok && write_all(f, o->metabolic_rate, sizeof(float), hw);
    ok = ok && write_all(f, o->sensory_radius, sizeof(float), hw);
    ok = ok && write_all(f, o->repro_cooldown, sizeof(float), hw);
    ok = ok && write_all(f, o->hunt_cooldown, sizeof(float), hw);
    ok = ok && write_all(f, o->lifetime_food, sizeof(float), hw);
    ok = ok && write_all(f, o->offspring_count, sizeof(uint32_t), hw);
    ok = ok && write_all(f, o->behaviour, sizeof(uint8_t), hw);
    ok = ok && write_all(f, o->life_stage, sizeof(uint8_t), hw);
    ok = ok && write_all(f, o->sleep_state, sizeof(uint8_t), hw);
    ok = ok && write_all(f, o->infected, sizeof(uint8_t), hw);
    ok = ok && write_all(f, o->pathogen_antigen, sizeof(float), hw);
    ok = ok && write_all(f, o->infection_timer, sizeof(float), hw);
    ok = ok && write_all(f, o->immune_memory, sizeof(float), hw);
    ok = ok && write_all(f, o->acclimated_temp, sizeof(float), hw);
    ok = ok && write_all(f, o->induced_armor, sizeof(float), hw);
    ok = ok && write_all(f, o->sensed_food, sizeof(float), hw);
    ok = ok && write_all(f, o->sensed_grad_x, sizeof(float), hw);
    ok = ok && write_all(f, o->sensed_grad_y, sizeof(float), hw);
    ok = ok && write_all(f, o->mem_food_x, sizeof(float), hw);
    ok = ok && write_all(f, o->mem_food_y, sizeof(float), hw);
    ok = ok && write_all(f, o->mem_food_val, sizeof(float), hw);
    ok = ok && write_all(f, o->mem_danger_x, sizeof(float), hw);
    ok = ok && write_all(f, o->mem_danger_y, sizeof(float), hw);
    ok = ok && write_all(f, o->mem_danger_val, sizeof(float), hw);
    ok = ok && write_all(f, o->genomes, sizeof(eid_genome_t), hw);
    ok = ok && write_all(f, o->diploids, sizeof(eid_diploid_genome_t), hw);
    ok = ok && write_all(f, o->brains, sizeof(eid_neural_net_t), hw);
    ok = ok && write_all(f, o->nn_hidden, sizeof(*o->nn_hidden), hw);

    if (fclose(f) != 0 || !ok)
        return EID_ERR_IO;
    return EID_OK;
}

eid_status_t eid_checkpoint_load(eid_simulation_t* sim, const char* path) {
    if (!sim || !path)
        return EID_ERR_INVALID_ARG;
    FILE* f = fopen(path, "rb");
    if (!f)
        return EID_ERR_IO;

    eid_checkpoint_header_t hdr;
    if (!read_all(f, &hdr, sizeof(hdr), 1) || hdr.magic != EIDOLON_CHECKPOINT_MAGIC ||
        hdr.version != 11U || hdr.gene_count != EID_GENE_COUNT) {
        fclose(f);
        return EID_ERR_INVALID_ARG;
    }

    eid_sim_config_t cfg;
    if (!read_all(f, &cfg, sizeof(cfg), 1)) {
        fclose(f);
        return EID_ERR_IO;
    }

    eid_status_t st = eid_simulation_init(sim, &cfg);
    if (st != EID_OK) {
        fclose(f);
        return st;
    }

    if (hdr.cell_count != sim->world.cell_count || hdr.high_water > sim->organisms.capacity) {
        eid_simulation_destroy(sim);
        fclose(f);
        return EID_ERR_INVALID_ARG;
    }

    bool ok = true;
    ok = ok && read_all(f, &sim->rng, sizeof(sim->rng), 1);
    ok = ok && read_all(f, &sim->timestep, sizeof(sim->timestep), 1);
    ok = ok && read_all(f, &sim->stats, sizeof(sim->stats), 1);
    ok = ok && read_all(f, sim->world.nutrients, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.temperature, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.toxicity, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.pheromone, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.carrion, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.plankton, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.alarm_pheromone, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.elevation, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.moisture, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.microbes, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.shrubs, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, sim->world.fruits, sizeof(float), hdr.cell_count);
    ok = ok && read_all(f, &sim->world.storm_x, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.storm_y, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.storm_radius, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.epoch_temp_offset, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.sea_level, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.volcanic_activity, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.epoch_index, sizeof(uint32_t), 1);
    ok = ok && read_all(f, &sim->world.oxygen, sizeof(float), 1);
    eid_world_compute_flow(&sim->world);
    ok = ok && read_all(f, &sim->world.co2, sizeof(float), 1);
    ok = ok && read_all(f, &sim->world.rainfall, sizeof(float), 1);

    uint32_t sp_count = 0U;
    ok = ok && read_all(f, &sp_count, sizeof(uint32_t), 1);
    ok = ok && read_all(f, &sim->species.active_count, sizeof(uint32_t), 1);
    ok = ok && read_all(f, &sim->species.next_species_id, sizeof(uint32_t), 1);
    if (sp_count <= sim->species.capacity) {
        sim->species.count = sp_count;
        ok = ok && read_all(f, sim->species.records, sizeof(eid_species_record_t), sp_count);
    } else {
        ok = false;
    }

    eid_organism_store_t* o = &sim->organisms;
    o->high_water = hdr.high_water;
    o->pool.alive_count = hdr.alive_count;
    ok = ok && read_all(f, &o->next_id, sizeof(o->next_id), 1);
    ok = ok && read_all(f, o->pool.generations, sizeof(uint32_t), o->capacity);
    ok = ok && read_all(f, o->pool.alive, sizeof(uint8_t), o->capacity);
    ok = ok && read_all(f, o->pool.free_list, sizeof(uint32_t), o->capacity);
    ok = ok && read_all(f, &o->pool.free_count, sizeof(o->pool.free_count), 1);

    uint32_t hw = hdr.high_water;
    ok = ok && read_all(f, o->id, sizeof(uint64_t), hw);
    ok = ok && read_all(f, o->parent_id, sizeof(uint64_t), hw);
    ok = ok && read_all(f, o->parent_b_id, sizeof(uint64_t), hw);
    ok = ok && read_all(f, o->species_id, sizeof(uint32_t), hw);
    ok = ok && read_all(f, o->generation, sizeof(uint32_t), hw);
    ok = ok && read_all(f, o->birth_tick, sizeof(uint64_t), hw);
    ok = ok && read_all(f, o->pos_x, sizeof(float), hw);
    ok = ok && read_all(f, o->pos_y, sizeof(float), hw);
    ok = ok && read_all(f, o->vel_x, sizeof(float), hw);
    ok = ok && read_all(f, o->vel_y, sizeof(float), hw);
    ok = ok && read_all(f, o->orientation, sizeof(float), hw);
    ok = ok && read_all(f, o->age, sizeof(float), hw);
    ok = ok && read_all(f, o->energy, sizeof(float), hw);
    ok = ok && read_all(f, o->gut_food, sizeof(float), hw);
    ok = ok && read_all(f, o->health, sizeof(float), hw);
    ok = ok && read_all(f, o->body_size, sizeof(float), hw);
    ok = ok && read_all(f, o->growth_stage, sizeof(float), hw);
    ok = ok && read_all(f, o->mass, sizeof(float), hw);
    ok = ok && read_all(f, o->max_energy, sizeof(float), hw);
    ok = ok && read_all(f, o->metabolic_rate, sizeof(float), hw);
    ok = ok && read_all(f, o->sensory_radius, sizeof(float), hw);
    ok = ok && read_all(f, o->repro_cooldown, sizeof(float), hw);
    ok = ok && read_all(f, o->hunt_cooldown, sizeof(float), hw);
    ok = ok && read_all(f, o->lifetime_food, sizeof(float), hw);
    ok = ok && read_all(f, o->offspring_count, sizeof(uint32_t), hw);
    ok = ok && read_all(f, o->behaviour, sizeof(uint8_t), hw);
    ok = ok && read_all(f, o->life_stage, sizeof(uint8_t), hw);
    ok = ok && read_all(f, o->sleep_state, sizeof(uint8_t), hw);
    ok = ok && read_all(f, o->infected, sizeof(uint8_t), hw);
    ok = ok && read_all(f, o->pathogen_antigen, sizeof(float), hw);
    ok = ok && read_all(f, o->infection_timer, sizeof(float), hw);
    ok = ok && read_all(f, o->immune_memory, sizeof(float), hw);
    ok = ok && read_all(f, o->acclimated_temp, sizeof(float), hw);
    ok = ok && read_all(f, o->induced_armor, sizeof(float), hw);
    ok = ok && read_all(f, o->sensed_food, sizeof(float), hw);
    ok = ok && read_all(f, o->sensed_grad_x, sizeof(float), hw);
    ok = ok && read_all(f, o->sensed_grad_y, sizeof(float), hw);
    ok = ok && read_all(f, o->mem_food_x, sizeof(float), hw);
    ok = ok && read_all(f, o->mem_food_y, sizeof(float), hw);
    ok = ok && read_all(f, o->mem_food_val, sizeof(float), hw);
    ok = ok && read_all(f, o->mem_danger_x, sizeof(float), hw);
    ok = ok && read_all(f, o->mem_danger_y, sizeof(float), hw);
    ok = ok && read_all(f, o->mem_danger_val, sizeof(float), hw);
    ok = ok && read_all(f, o->genomes, sizeof(eid_genome_t), hw);
    ok = ok && read_all(f, o->diploids, sizeof(eid_diploid_genome_t), hw);
    ok = ok && read_all(f, o->brains, sizeof(eid_neural_net_t), hw);
    ok = ok && read_all(f, o->nn_hidden, sizeof(*o->nn_hidden), hw);

    fclose(f);
    if (!ok || eid_simulation_state_hash(sim) != hdr.state_hash) {
        eid_simulation_destroy(sim);
        return EID_ERR_NUMERIC;
    }
    (void)eid_world_recompute_total_nutrients(&sim->world);
    eid_spatial_grid_rebuild(&sim->spatial_grid, &sim->organisms);
    return EID_OK;
}

eid_status_t eid_export_sql_snapshot(const eid_simulation_t* sim, const char* experiment_name,
                                     const char* path) {
    if (!sim || !path)
        return EID_ERR_INVALID_ARG;
    FILE* f = fopen(path, "w");
    if (!f)
        return EID_ERR_IO;
    const char* name = experiment_name ? experiment_name : "eidolon_experiment";
    fprintf(f, "-- Eidolon SQL Snapshot Export (tick %" PRIu64 ")\n", sim->stats.tick);
    fprintf(f, "BEGIN;\n");
    fprintf(f,
            "INSERT INTO population_snapshot "
            "(experiment_name, seed, tick, population, total_births, total_deaths, "
            "total_mutations, total_energy, total_nutrients, mean_generation, genetic_variance, "
            "state_hash) "
            "VALUES ('%s', %" PRIu64 ", %" PRIu64 ", %u, %" PRIu64 ", %" PRIu64 ", "
            "%" PRIu64 ", %.4f, %.4f, %.4f, %.6f, '%016" PRIx64 "');\n",
            name, sim->config.seed, sim->stats.tick, sim->stats.population, sim->stats.total_births,
            sim->stats.total_deaths, sim->stats.total_mutations, sim->stats.total_organism_energy,
            sim->stats.total_world_nutrients, sim->stats.mean_generation,
            sim->stats.genetic_variance, sim->stats.state_hash);
    fprintf(f, "COMMIT;\n");
    if (fclose(f) != 0)
        return EID_ERR_IO;
    return EID_OK;
}
