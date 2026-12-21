#include "eidolon/core/simulation.h"
#include "test_common.h"

int main(void) {
    /* 1. Determinism: identical seeds & configs must produce identical state hashes */
    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.seed = 424242ULL;
    cfg.initial_population = 100U;
    cfg.max_population = 1024U;
    cfg.worker_threads = 1U;

    eid_simulation_t s1, s2;
    TEST_ASSERT(eid_simulation_init(&s1, &cfg) == EID_OK);
    TEST_ASSERT(eid_simulation_init(&s2, &cfg) == EID_OK);
    TEST_ASSERT(s1.stats.state_hash == s2.stats.state_hash);

    for (int t = 0; t < 200; ++t) {
        eid_simulation_step(&s1);
        eid_simulation_step(&s2);
    }
    TEST_ASSERT(s1.stats.tick == 200ULL);
    TEST_ASSERT(s1.stats.population == s2.stats.population);
    TEST_ASSERT(s1.stats.total_births == s2.stats.total_births);
    TEST_ASSERT(s1.stats.total_deaths == s2.stats.total_deaths);
    TEST_ASSERT(s1.stats.state_hash == s2.stats.state_hash);

    /* Multi-species coexistence verification: biosphere must sustain >1 active species! */
    TEST_ASSERT(s1.stats.active_species >= 2U);
    TEST_ASSERT(s1.stats.species_entropy > 0.1f);

    /* 2. Multithreaded determinism: 4 workers must match single-threaded hash! */
    eid_sim_config_t cfg_mt = cfg;
    cfg_mt.worker_threads = 4U;
    eid_simulation_t s_mt;
    TEST_ASSERT(eid_simulation_init(&s_mt, &cfg_mt) == EID_OK);
    for (int t = 0; t < 200; ++t) {
        eid_simulation_step(&s_mt);
    }
    TEST_ASSERT(s_mt.stats.state_hash == s1.stats.state_hash);
    eid_simulation_destroy(&s_mt);

    /* 3. Different seed produces different state */
    eid_sim_config_t cfg_diff = cfg;
    cfg_diff.seed = 999999ULL;
    eid_simulation_t s3;
    TEST_ASSERT(eid_simulation_init(&s3, &cfg_diff) == EID_OK);
    for (int t = 0; t < 50; ++t) {
        eid_simulation_step(&s3);
    }
    TEST_ASSERT(s3.stats.state_hash != s1.stats.state_hash);

    eid_simulation_destroy(&s1);
    eid_simulation_destroy(&s2);
    eid_simulation_destroy(&s3);

    /* 4. Ecological test: starvation death + carrion/nutrient recycling in empty world */
    eid_sim_config_t starve_cfg = eid_sim_config_default();
    starve_cfg.initial_population = 10U;
    starve_cfg.initial_energy = 12.0f;
    starve_cfg.predation_enabled = false;
    starve_cfg.pathogens_enabled = false;
    starve_cfg.world.initial_density = 0.0f;
    starve_cfg.world.cluster_count = 0U;
    starve_cfg.world.regeneration_rate = 0.0f;
    starve_cfg.recycling_enabled = true;

    eid_simulation_t starve;
    TEST_ASSERT(eid_simulation_init(&starve, &starve_cfg) == EID_OK);
    double nutrients_start = eid_world_recompute_total_nutrients(&starve.world);
    TEST_ASSERT_NEAR(nutrients_start, 0.0, 1e-6);

    for (int t = 0; t < 600; ++t) {
        eid_simulation_step(&starve);
    }
    TEST_ASSERT(starve.stats.population == 0U);
    TEST_ASSERT(starve.stats.total_deaths == 10ULL);
    TEST_ASSERT(starve.stats.deaths_starvation >= 1ULL);
    TEST_ASSERT(starve.stats.total_world_nutrients > 0.0 || starve.stats.total_world_carrion > 0.0);
    eid_simulation_destroy(&starve);

    /* 5. Ecological test: long-horizon self-sustaining multi-species food web (1500 ticks) */
    eid_sim_config_t sustain_cfg = eid_sim_config_default();
    sustain_cfg.seed = 42ULL;
    sustain_cfg.initial_population = 140U;
    sustain_cfg.max_population = 4096U;

    eid_simulation_t sustain;
    TEST_ASSERT(eid_simulation_init(&sustain, &sustain_cfg) == EID_OK);
    for (int t = 0; t < 1500; ++t) {
        eid_simulation_step(&sustain);
    }
    TEST_ASSERT(sustain.stats.population >= 30U);
    TEST_ASSERT(sustain.stats.active_species >= 3U);
    TEST_ASSERT(sustain.stats.herbivore_count >= 40U);
    TEST_ASSERT(sustain.stats.herbivore_count > sustain.stats.predator_count);
    TEST_ASSERT(sustain.food_web.edge_count > 0U);
    TEST_ASSERT(sustain.stats.total_births > 0ULL);
    TEST_ASSERT(sustain.stats.mean_generation > 0.0f);
    eid_simulation_destroy(&sustain);

    TEST_RETURN();
}
