#include <stdio.h>
#include "eidolon/persistence/checkpoint.h"
#include "test_common.h"

int main(void) {
    const char* ckpt_path = "test_world_ckpt.eid";
    const char* sql_path = "test_snapshot.sql";

    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.seed = 314159ULL;
    cfg.initial_population = 40U;
    cfg.max_population = 256U;

    eid_simulation_t original, restored;
    TEST_ASSERT(eid_simulation_init(&original, &cfg) == EID_OK);
    for (int t = 0; t < 50; ++t) {
        eid_simulation_step(&original);
    }

    TEST_ASSERT(eid_checkpoint_save(&original, ckpt_path) == EID_OK);
    TEST_ASSERT(eid_checkpoint_load(&restored, ckpt_path) == EID_OK);
    TEST_ASSERT(restored.stats.tick == original.stats.tick);
    TEST_ASSERT(restored.stats.state_hash == original.stats.state_hash);

    /* Advancing both from the checkpoint must remain bit-for-bit identical! */
    for (int t = 0; t < 100; ++t) {
        eid_simulation_step(&original);
        eid_simulation_step(&restored);
    }
    TEST_ASSERT(restored.stats.state_hash == original.stats.state_hash);
    TEST_ASSERT(restored.stats.population == original.stats.population);

    /* SQL export produces a non-empty file */
    TEST_ASSERT(eid_export_sql_snapshot(&restored, "ckpt_test", sql_path) == EID_OK);
    FILE* f = fopen(sql_path, "r");
    TEST_ASSERT(f != NULL);
    if (f) {
        fseek(f, 0, SEEK_END);
        TEST_ASSERT(ftell(f) > 50);
        fclose(f);
    }

    remove(ckpt_path);
    remove(sql_path);
    eid_simulation_destroy(&original);
    eid_simulation_destroy(&restored);

    TEST_RETURN();
}
