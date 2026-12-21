#include "eidolon/behaviour/neural_network.h"
#include "eidolon/behaviour/utility_ai.h"
#include "eidolon/ecology/disturbances.h"
#include "test_common.h"

int main(void) {
    /* 1. Neural network determinism, boundedness, and mutation */
    eid_rng_t r1, r2;
    eid_rng_seed(&r1, 555ULL, 1ULL);
    eid_rng_seed(&r2, 555ULL, 1ULL);

    eid_neural_net_t nn1, nn2;
    eid_nn_init_random(&nn1, &r1, 0.6f);
    eid_nn_init_random(&nn2, &r2, 0.6f);
    TEST_ASSERT(nn1.active_synapses > 0U && nn1.active_synapses <= 108U);

    float in[EID_NN_INPUTS] = {0.4f, 0.8f, 0.3f, -0.2f, 0.0f, 0.1f, 0.5f, 0.0f};
    float o1[EID_NN_OUTPUTS], o2[EID_NN_OUTPUTS];
    eid_nn_forward(&nn1, in, o1);
    eid_nn_forward(&nn2, in, o2);
    for (int i = 0; i < EID_NN_OUTPUTS; ++i) {
        TEST_ASSERT_NEAR(o1[i], o2[i], 1e-6f);
        TEST_ASSERT(o1[i] >= -1.0f && o1[i] <= 1.0f);
    }

    for (int m = 0; m < 10; ++m) {
        eid_nn_mutate(&nn2, 0.5f, 0.4f, &r2);
    }
    TEST_ASSERT(nn2.active_synapses >= 4U && nn2.active_synapses <= 108U);
    eid_nn_forward(&nn2, in, o2);
    bool changed = false;
    for (int i = 0; i < EID_NN_OUTPUTS; ++i) {
        if (fabsf(o1[i] - o2[i]) > 1e-5f)
            changed = true;
    }
    TEST_ASSERT(changed);

    /* 2. Utility AI selects expected dominant behaviours */
    eid_genome_t g;
    eid_genome_init_default(&g);
    g.genes[EID_GENE_FEAR_RESPONSE] = 0.95f;
    eid_utility_inputs_t ui = {0};
    ui.threat_urgency = 0.9f;
    eid_utility_scores_t us;
    eid_utility_evaluate(&g, &ui, &us);
    TEST_ASSERT(us.selected == EID_EXT_FLEE);

    ui.threat_urgency = 0.0f;
    ui.hunger = 0.9f;
    ui.food_grad_mag = 0.8f;
    g.genes[EID_GENE_FOOD_PREFERENCE] = 0.05f;
    eid_utility_evaluate(&g, &ui, &us);
    TEST_ASSERT(us.selected == EID_EXT_FORAGE);

    ui.food_grad_mag = 0.0f;
    ui.prey_opportunity = 0.95f;
    g.genes[EID_GENE_FOOD_PREFERENCE] = 0.95f;
    g.genes[EID_GENE_AGGRESSION] = 0.95f;
    eid_utility_evaluate(&g, &ui, &us);
    TEST_ASSERT(us.selected == EID_EXT_HUNT);

    /* 3. Ecological disturbances */
    eid_sim_config_t cfg = eid_sim_config_default();
    cfg.initial_population = 0U;
    cfg.max_population = 16U;
    eid_simulation_t sim;
    TEST_ASSERT(eid_simulation_init(&sim, &cfg) == EID_OK);

    double before = eid_world_recompute_total_nutrients(&sim.world);
    eid_disturbance_apply(&sim, EID_DISTURB_RESOURCE_COLLAPSE, 0.5f);
    double after = eid_world_recompute_total_nutrients(&sim.world);
    TEST_ASSERT_NEAR(after, before * 0.5, 1e-2);

    float temp0 = sim.world.temperature[0];
    eid_disturbance_apply(&sim, EID_DISTURB_TEMP_SHIFT, 5.0f);
    TEST_ASSERT_NEAR(sim.world.temperature[0], temp0 + 5.0f, 1e-4f);

    /* 4. Predation resolution */
    eid_genome_t g_herb = g;
    g_herb.genes[EID_GENE_FOOD_PREFERENCE] = 0.05f;
    g_herb.genes[EID_GENE_BODY_SIZE] = 0.8f;
    g_herb.genes[EID_GENE_FEAR_RESPONSE] = 0.0f;

    eid_genome_t g_carn = g;
    g_carn.genes[EID_GENE_FOOD_PREFERENCE] = 0.95f;
    g_carn.genes[EID_GENE_BODY_SIZE] = 2.5f;
    g_carn.genes[EID_GENE_AGGRESSION] = 1.0f;

    eid_spawn_params_t sp = {0};
    sp.initial_energy = 50.0f;
    sp.genome = &g_herb;
    eid_handle_t prey = eid_organism_spawn(&sim.organisms, &sp);
    sp.genome = &g_carn;
    eid_handle_t pred = eid_organism_spawn(&sim.organisms, &sp);

    /* Herbivore cannot hunt predator */
    TEST_ASSERT(!eid_ecology_resolve_predation(&sim, prey.index, pred.index, 0.1f));
    /* Large aggressive carnivore hunts until capture (prob high) */
    bool captured = false;
    for (int attempt = 0; attempt < 25 && !captured; ++attempt) {
        captured = eid_ecology_resolve_predation(&sim, pred.index, prey.index, 0.1f);
    }
    TEST_ASSERT(captured);
    TEST_ASSERT(!eid_entity_pool_is_valid(&sim.organisms.pool, prey));

    eid_simulation_destroy(&sim);
    TEST_RETURN();
}
