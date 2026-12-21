#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "eidolon/core/simulation.h"
#include "eidolon/persistence/checkpoint.h"

static void print_usage(const char* prog) {
    printf(
        "Eidolon v%d.%d.%d — Artificial Life and Evolutionary Ecosystem Simulator\n"
        "\n"
        "Usage:\n"
        "  %s run [options]\n"
        "  %s --help\n"
        "\n"
        "Options:\n"
        "  --seed <u64>              Master RNG seed (default: 12345)\n"
        "  --ticks <u64>             Number of simulation ticks (default: 1000)\n"
        "  --init-pop <u32>          Initial population (default: 120)\n"
        "  --max-pop <u32>           Maximum population capacity (default: 4096)\n"
        "  --width <f32>             World width (default: 512.0)\n"
        "  --height <f32>            World height (default: 512.0)\n"
        "  --report-every <u64>      Print/record summary every N ticks (default: 100)\n"
        "  --no-mutation             Disable genetic mutation\n"
        "  --no-recycling            Disable nutrient recycling on death\n"
        "  --csv <path>              Write tick statistics to CSV file\n"
        "  --save-checkpoint <path>  Save binary checkpoint (EID1) at end of run\n"
        "  --load-checkpoint <path>  Resume or branch from a binary checkpoint\n"
        "  --export-sql <path>       Export final snapshot as SQL transaction\n"
        "  --headless                Run headless (default)\n"
        "  --help                    Show this help message\n",
        EIDOLON_VERSION_MAJOR,
        EIDOLON_VERSION_MINOR,
        EIDOLON_VERSION_PATCH,
        prog,
        prog
    );
}

static void write_csv_header(FILE* f) {
    fprintf(
        f,
        "tick,population,total_births,total_deaths,deaths_starvation,deaths_age,"
        "total_mutations,total_energy,total_nutrients,mean_generation,mean_age,"
        "mean_speed,mean_body_size,mean_efficiency,mean_sensory_radius,"
        "genetic_variance,state_hash\n"
    );
}

static void write_csv_row(FILE* f, const eid_sim_stats_t* s) {
    fprintf(
        f,
        "%" PRIu64 ",%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ","
        "%" PRIu64 ",%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%.6f,%016" PRIx64 "\n",
        s->tick, s->population, s->total_births, s->total_deaths,
        s->deaths_starvation, s->deaths_age, s->total_mutations,
        s->total_organism_energy, s->total_world_nutrients,
        s->mean_generation, s->mean_age, s->mean_speed,
        s->mean_body_size, s->mean_efficiency, s->mean_sensory_radius,
        s->genetic_variance, s->state_hash
    );
}

int main(int argc, char** argv) {
    eid_sim_config_t cfg = eid_sim_config_default();
    uint64_t total_ticks = 1000ULL;
    uint64_t report_every = 100ULL;
    const char* csv_path = NULL;
    const char* save_ckpt = NULL;
    const char* load_ckpt = NULL;
    const char* export_sql = NULL;

    int i = 1;
    if (i < argc && strcmp(argv[i], "run") == 0) {
        i++;
    }

    for (; i < argc; ++i) {
        const char* arg = argv[i];
        if (strcmp(arg, "--help") == 0 || strcmp(arg, "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else if (strcmp(arg, "--headless") == 0) {
            /* Headless mode */
        } else if (strcmp(arg, "--no-mutation") == 0) {
            cfg.mutation_enabled = false;
        } else if (strcmp(arg, "--no-recycling") == 0) {
            cfg.recycling_enabled = false;
        } else if (strcmp(arg, "--seed") == 0 && i + 1 < argc) {
            cfg.seed = strtoull(argv[++i], NULL, 10);
        } else if (strcmp(arg, "--ticks") == 0 && i + 1 < argc) {
            total_ticks = strtoull(argv[++i], NULL, 10);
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

    if (report_every == 0ULL) {
        report_every = 1ULL;
    }

    eid_simulation_t sim;
    eid_status_t st = load_ckpt ? eid_checkpoint_load(&sim, load_ckpt)
                                : eid_simulation_init(&sim, &cfg);
    if (st != EID_OK) {
        fprintf(stderr, "Failed to initialize/load simulation: %s\n", eid_status_str(st));
        return 1;
    }

    FILE* csv = NULL;
    if (csv_path) {
        csv = fopen(csv_path, "w");
        if (!csv) {
            fprintf(stderr, "Failed to open CSV output file: %s\n", csv_path);
            eid_simulation_destroy(&sim);
            return 1;
        }
        write_csv_header(csv);
        write_csv_row(csv, &sim.stats);
    }

    printf(
        "Eidolon v%d.%d.%d | seed=%" PRIu64 " ticks=%" PRIu64 " start_tick=%" PRIu64
        " pop=%u max_pop=%u world=%.0fx%.0f\n",
        EIDOLON_VERSION_MAJOR, EIDOLON_VERSION_MINOR, EIDOLON_VERSION_PATCH,
        sim.config.seed, total_ticks, sim.stats.tick,
        sim.stats.population, sim.config.max_population,
        sim.world.config.width, sim.world.config.height
    );

    for (uint64_t t = 0; t < total_ticks; ++t) {
        eid_simulation_step(&sim);
        if ((sim.stats.tick % report_every) == 0ULL || t + 1ULL == total_ticks) {
            printf(
                "  tick=%6" PRIu64 " pop=%5u births=%5" PRIu64 " deaths=%5" PRIu64
                " gen=%5.2f nutr=%9.1f var=%.4f hash=%016" PRIx64 "\n",
                sim.stats.tick, sim.stats.population,
                sim.stats.total_births, sim.stats.total_deaths,
                sim.stats.mean_generation, sim.stats.total_world_nutrients,
                sim.stats.genetic_variance, sim.stats.state_hash
            );
            if (csv) {
                write_csv_row(csv, &sim.stats);
            }
        }
    }

    if (save_ckpt) {
        st = eid_checkpoint_save(&sim, save_ckpt);
        if (st != EID_OK) {
            fprintf(stderr, "Failed to save checkpoint %s: %s\n", save_ckpt, eid_status_str(st));
        } else {
            printf("Saved checkpoint: %s\n", save_ckpt);
        }
    }

    if (export_sql) {
        st = eid_export_sql_snapshot(&sim, "cli_run", export_sql);
        if (st != EID_OK) {
            fprintf(stderr, "Failed to export SQL %s: %s\n", export_sql, eid_status_str(st));
        } else {
            printf("Exported SQL snapshot: %s\n", export_sql);
        }
    }

    if (csv) {
        fclose(csv);
    }
    eid_simulation_destroy(&sim);
    return 0;
}
