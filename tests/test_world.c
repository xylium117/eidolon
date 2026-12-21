#include "eidolon/world/world.h"
#include "test_common.h"

int main(void) {
    /* 1. Toroidal boundary wrapping & shortest delta */
    eid_world_config_t cfg = eid_world_config_default();
    cfg.width = 100.0f;
    cfg.height = 100.0f;
    cfg.grid_width = 10U;
    cfg.grid_height = 10U;
    cfg.boundary_mode = EID_BOUNDARY_TOROIDAL;
    cfg.initial_density = 0.0f;
    cfg.cluster_count = 0U;
    cfg.diffusion_coeff = 50.0f; /* Intentionally high to trigger substepping */
    cfg.max_cell_nutrient = 100.0f;

    eid_world_t w;
    TEST_ASSERT(eid_world_init(&w, &cfg, NULL) == EID_OK);

    eid_vec2_t pos = eid_vec2_make(-5.0f, 105.0f);
    eid_vec2_t vel = eid_vec2_make(1.0f, -1.0f);
    eid_world_apply_boundary(&w, &pos, &vel);
    TEST_ASSERT_NEAR(pos.x, 95.0f, 1e-4f);
    TEST_ASSERT_NEAR(pos.y, 5.0f, 1e-4f);

    eid_vec2_t d = eid_world_delta(&w, eid_vec2_make(95.0f, 5.0f), eid_vec2_make(5.0f, 95.0f));
    TEST_ASSERT_NEAR(d.x, 10.0f, 1e-4f);
    TEST_ASSERT_NEAR(d.y, -10.0f, 1e-4f);

    /* 2. Diffusion mass conservation & substep stability */
    eid_world_deposit_nutrient(&w, 55.0f, 55.0f, 80.0f);
    double mass_before = eid_world_recompute_total_nutrients(&w);
    eid_world_diffuse_nutrients(&w, 2.0f); /* raw lambda = 50*2 / 100 = 1.0 > 0.25 */
    TEST_ASSERT(w.last_substeps >= 4U);
    double mass_after = eid_world_recompute_total_nutrients(&w);
    TEST_ASSERT_NEAR(mass_before, mass_after, 1e-3);

    for (uint32_t i = 0; i < w.cell_count; ++i) {
        TEST_ASSERT(isfinite(w.nutrients[i]));
        TEST_ASSERT(w.nutrients[i] >= 0.0f && w.nutrients[i] <= cfg.max_cell_nutrient);
    }

    /* 3. Non-negative capped consumption */
    float taken = eid_world_consume_nutrient(&w, 55.0f, 55.0f, 9999.0f);
    TEST_ASSERT(taken >= 0.0f);
    TEST_ASSERT_NEAR(eid_world_sample_nutrient(&w, 55.0f, 55.0f), 0.0f, 1e-6f);

    eid_world_destroy(&w);

    /* 4. Reflective boundary */
    cfg.boundary_mode = EID_BOUNDARY_REFLECTIVE;
    TEST_ASSERT(eid_world_init(&w, &cfg, NULL) == EID_OK);
    pos = eid_vec2_make(-2.0f, 50.0f);
    vel = eid_vec2_make(-10.0f, 0.0f);
    eid_world_apply_boundary(&w, &pos, &vel);
    TEST_ASSERT(pos.x >= 0.0f && vel.x > 0.0f);
    eid_world_destroy(&w);

    TEST_RETURN();
}
