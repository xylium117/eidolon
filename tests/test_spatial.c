#include "eidolon/spatial/spatial_grid.h"
#include "test_common.h"

int main(void) {
    eid_world_config_t wcfg = eid_world_config_default();
    wcfg.width = 100.0f;
    wcfg.height = 100.0f;
    wcfg.boundary_mode = EID_BOUNDARY_TOROIDAL;

    eid_world_t w;
    TEST_ASSERT(eid_world_init(&w, &wcfg, NULL) == EID_OK);

    eid_organism_store_t store;
    TEST_ASSERT(eid_organism_store_init(&store, 16) == EID_OK);

    eid_genome_t g;
    eid_genome_init_default(&g);

    eid_spawn_params_t sp = {0};
    sp.genome = &g;
    sp.initial_energy = 50.0f;
    sp.position = eid_vec2_make(2.0f, 2.0f);
    eid_handle_t h0 = eid_organism_spawn(&store, &sp);

    /* Across toroidal wrap boundary — Euclidean dist ~4.24 from (2,2) */
    sp.position = eid_vec2_make(99.0f, 99.0f);
    eid_handle_t h1 = eid_organism_spawn(&store, &sp);

    /* Far away */
    sp.position = eid_vec2_make(50.0f, 50.0f);
    (void)eid_organism_spawn(&store, &sp);

    eid_spatial_grid_t grid;
    TEST_ASSERT(eid_spatial_grid_init(&grid, 100.0f, 100.0f, 10U, 10U, 16U) == EID_OK);
    eid_spatial_grid_rebuild(&grid, &store);

    uint32_t found[8];
    uint32_t n =
        eid_spatial_grid_query_radius(&grid, &w, &store, 2.0f, 2.0f, 6.0f, h0.index, found, 8U);
    TEST_ASSERT(n == 1U);
    TEST_ASSERT(found[0] == h1.index);

    eid_spatial_grid_destroy(&grid);
    eid_organism_store_destroy(&store);
    eid_world_destroy(&w);

    TEST_RETURN();
}
