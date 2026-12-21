#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/core/simulation.h"
#include "eidolon/experiment/batch.h"
#include "eidolon/persistence/checkpoint.h"
#include "eidolon/persistence/sqlite_store.h"
#include "eidolon/ui/gui_app.h"

static void print_usage(const char* prog) {
    printf("Eidolon v%d.%d.%d — Artificial Life and Evolutionary Ecosystem Simulator\n"
           "\n"
           "Usage:\n"
           "  %s                        Launch interactive OpenGL + ImGui Research Workstation\n"
           "  %s run [options]          Run headless simulation\n"
           "  %s sweep [options]        Run multi-seed batch experiment sweep\n"
           "  %s benchmark [options]    Run built-in performance benchmark\n"
           "  %s --help                 Show this help message\n"
           "\n"
           "Options:\n"
           "  --config <json>           Load experiment parameters from JSON file\n"
           "  --seed <u64>              Master RNG seed (default: 12345)\n"
           "  --seeds <u32>             Number of seeds for sweep mode (default: 5)\n"
           "  --ticks <u64>             Number of simulation ticks (default: 1000)\n"
           "  --threads <u32>           Worker threads (1 = deterministic single-threaded)\n"
           "  --init-pop <u32>          Initial population (default: 120)\n"
           "  --max-pop <u32>           Maximum population capacity (default: 4096)\n"
           "  --width <f32>             World width (default: 512.0)\n"
           "  --height <f32>            World height (default: 512.0)\n"
           "  --report-every <u64>      Print/record summary every N ticks (default: 100)\n"
           "  --no-mutation             Disable genetic mutation\n"
           "  --no-recycling            Disable nutrient recycling on death\n"
           "  --no-predation            Disable predator-prey interactions\n"
           "  --no-pheromones           Disable chemical pheromone signalling\n"
           "  --csv <path>              Write tick statistics or sweep summary to CSV\n"
           "  --sqlite <path>           Stream live snapshots and species into SQLite .db\n"
           "  --save-checkpoint <path>  Save binary checkpoint (EID2) at end of run\n"
           "  --load-checkpoint <path>  Resume or branch from a binary checkpoint\n"
           "  --export-sql <path>       Export final snapshot as SQL transaction\n"
           "  --headless                Force headless execution\n",
           EIDOLON_VERSION_MAJOR, EIDOLON_VERSION_MINOR, EIDOLON_VERSION_PATCH, prog, prog, prog,
           prog, prog);
}

static void write_csv_header(FILE* f) {
    fprintf(f, "tick,population,herbivores,predators,active_species,total_births,total_deaths,"
               "deaths_starvation,deaths_age,deaths_predation,deaths_toxicity,total_mutations,"
               "total_energy,total_nutrients,mean_generation,mean_age,mean_speed,mean_body_size,"
               "mean_efficiency,mean_sensory_radius,genetic_variance,species_entropy,state_hash\n");
}

static void write_csv_row(FILE* f, const eid_sim_stats_t* s) {
    fprintf(f,
            "%" PRIu64 ",%u,%u,%u,%u,%" PRIu64 ",%" PRIu64 ","
            "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
            "%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.6f,%.4f,%016" PRIx64 "\n",
            s->tick, s->population, s->herbivore_count, s->predator_count, s->active_species,
            s->total_births, s->total_deaths, s->deaths_starvation, s->deaths_age,
            s->deaths_predation, s->deaths_toxicity, s->total_mutations, s->total_organism_energy,
            s->total_world_nutrients, s->mean_generation, s->mean_age, s->mean_speed,
            s->mean_body_size, s->mean_efficiency, s->mean_sensory_radius, s->genetic_variance,
            s->species_entropy, s->state_hash);
}

int main(int argc, char** argv) {
    eid_sim_config_t cfg = eid_sim_config_default();
    uint64_t total_ticks = 1000ULL;
    uint64_t report_every = 100ULL;
    uint32_t sweep_seeds = 5U;
    const char* csv_path = NULL;
    const char* sqlite_path = NULL;
    const char* save_ckpt = NULL;
    const char* load_ckpt = NULL;
    const char* export_sql = NULL;
    const char* config_json = NULL;

    bool mode_gui = true;
    bool mode_sweep = false;
    bool mode_bench = false;

    int i = 1;
    if (i < argc) {
        if (strcmp(argv[i], "run") == 0) {
            mode_gui = false;
            i++;
        } else if (strcmp(argv[i], "sweep") == 0) {
            mode_gui = false;
            mode_sweep = true;
            i++;
        } else if (strcmp(argv[i], "benchmark") == 0) {
            mode_gui = false;
            mode_bench = true;
            i++;
        }
    }

    for (; i < argc; ++i) {
        const char* arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(arg, "--headless") == 0) {
            mode_gui = false;
        } else if (strcmp(arg, "--no-mutation") == 0) {
            cfg.mutation_enabled = false;
        } else if (strcmp(arg, "--no-recycling") == 0) {
            cfg.recycling_enabled = false;
        } else if (strcmp(arg, "--no-predation") == 0) {
            cfg.predation_enabled = false;
        } else if (strcmp(arg, "--no-pheromones") == 0) {
            cfg.pheromones_enabled = false;
        } else if (strcmp(arg, "--config") == 0 && i + 1 < argc) {
            config_json = argv[++i];
        } else if (strcmp(arg, "--seed") == 0 && i + 1 < argc) {
            cfg.seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--seeds") == 0 && i + 1 < argc) {
            sweep_seeds = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--ticks") == 0 && i + 1 < argc) {
            total_ticks = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--threads") == 0 && i + 1 < argc) {
            cfg.worker_threads = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--init-pop") == 0 && i + 1 < argc) {
            cfg.initial_population = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--max-pop") == 0 && i + 1 < argc) {
            cfg.max_population = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--width") == 0 && i + 1 < argc) {
            cfg.world.width = (float)atof(argv[++i]);
        } else if (strcmp(arg, "--height") == 0 && i + 1 < argc) {
            cfg.world.height = (float)atof(argv[++i]);
        } else if (strcmp(arg, "--report-every") == 0 && i + 1 < argc) {
            report_every = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--csv") == 0 && i + 1 < argc) {
            csv_path = argv[++i];
        } else if (strcmp(arg, "--sqlite") == 0 && i + 1 < argc) {
            sqlite_path = argv[++i];
        } else if (strcmp(arg, "--save-checkpoint") == 0 && i + 1 < argc) {
            save_ckpt = argv[++i];
        } else if (strcmp(arg, "--load-checkpoint") == 0 && i + 1 < argc) {
            load_ckpt = argv[++i];
        } else if (strcmp(arg, "--export-sql") == 0 && i + 1 < argc) {
            export_sql = argv[++i];
        } else {
            fprintf(stderr, "Unknown or incomplete argument: %s\n", arg);
            print_usage(argv[0]);
            return 2;
        }
    }

    if (config_json) {
        eid_status_t st = eid_config_load_json(config_json, &cfg, &total_ticks);
        if (st != EID_OK) {
            fprintf(stderr, "Failed to load JSON config %s: %s\n", config_json, eid_status_str(st));
            return 1;
        }
    }

    if (mode_bench) {
        eid_experiment_run_benchmark(cfg.worker_threads > 0U ? cfg.worker_threads : 1U);
        return 0;
    }

    if (mode_sweep) {
        eid_status_t st =
            eid_experiment_run_sweep(&cfg, cfg.seed, sweep_seeds, total_ticks, csv_path);
        return (st == EID_OK) ? 0 : 1;
    }

    if (mode_gui) {
        return eid_gui_run(&cfg, sqlite_path);
    }

    if (report_every == 0ULL)
        report_every = 1ULL;

    eid_simulation_t sim;
    eid_status_t st =
        load_ckpt ? eid_checkpoint_load(&sim, load_ckpt) : eid_simulation_init(&sim, &cfg);
    if (st != EID_OK) {
        fprintf(stderr, "Failed to initialize/load simulation: %s\n", eid_status_str(st));
        return 1;
    }

    eid_sqlite_store_t* db = NULL;
    if (sqlite_path) {
        st = eid_sqlite_store_open(&db, sqlite_path, "headless_run");
        if (st != EID_OK) {
            fprintf(stderr, "Warning: could not open SQLite DB %s (%s)\n", sqlite_path,
                    eid_status_str(st));
        } else {
            (void)eid_sqlite_store_record_snapshot(db, &sim);
        }
    }

    FILE* csv = NULL;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (!csv) {
            fprintf(stderr, "Failed to open CSV output file: %s\n", csv_path);
            if (db)
                eid_sqlite_store_close(db);
            eid_simulation_destroy(&sim);
            return 1;
        }
        write_csv_header(csv);
        write_csv_row(csv, &sim.stats);
    }

    printf("Eidolon v%d.%d.%d | seed=%" PRIu64 " ticks=%" PRIu64
           " threads=%u pop=%u max_pop=%u world=%.0fx%.0f\n",
           EIDOLON_VERSION_MAJOR, EIDOLON_VERSION_MINOR, EIDOLON_VERSION_PATCH, sim.config.seed,
           total_ticks, sim.config.worker_threads, sim.stats.population, sim.config.max_population,
           sim.world.config.width, sim.world.config.height);

    for (uint64_t t = 0; t < total_ticks; ++t) {
        eid_simulation_step(&sim);
        if ((sim.stats.tick % report_every) == 0ULL || t + 1ULL == total_ticks) {
            printf(
                "  tick=%6" PRIu64
                " pop=%5u (H:%4u P:%3u S:%3u Sym:%3u Par:%3u) sp=%3u H=%.2f edges=%2u gen=%4.2f\n",
                sim.stats.tick, sim.stats.population, sim.stats.herbivore_count,
                sim.stats.predator_count, sim.stats.scavenger_count, sim.stats.symbiont_count,
                sim.stats.parasite_count, sim.stats.active_species, sim.stats.species_entropy,
                sim.food_web.edge_count, sim.stats.mean_generation);
            if (csv)
                write_csv_row(csv, &sim.stats);
            if (db)
                (void)eid_sqlite_store_record_snapshot(db, &sim);
        }
    }

    if (save_ckpt) {
        st = eid_checkpoint_save(&sim, save_ckpt);
        if (st == EID_OK)
            printf("Saved checkpoint: %s\n", save_ckpt);
    }
    if (export_sql) {
        st = eid_export_sql_snapshot(&sim, "cli_run", export_sql);
        if (st == EID_OK)
            printf("Exported SQL snapshot: %s\n", export_sql);
    }

    if (csv)
        fclose(csv);
    if (db)
        eid_sqlite_store_close(db);
    eid_simulation_destroy(&sim);
    return 0;
}
