#include "eidolon/analytics/analytics.h"
#include "eidolon/analytics/lineage.h"
#include "eidolon/genetics/speciation.h"
#include "eidolon/rendering/render_state.h"
#include "test_common.h"

int main(void) {
    /* 1. Crossover modes */
    eid_genome_t a, b, child;
    eid_genome_init_default(&a);
    eid_genome_init_default(&b);
    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        const eid_gene_spec_t* s = eid_gene_spec_get((eid_gene_id_t)i);
        a.genes[i] = s->min_val;
        b.genes[i] = s->max_val;
    }
    eid_genome_crossover(&a, &b, &child, EID_CROSSOVER_WEIGHTED, 0.25f, NULL);
    TEST_ASSERT_NEAR(eid_genome_normalize_gene(EID_GENE_MAX_SPEED, child.genes[EID_GENE_MAX_SPEED]),
                     0.75f, 1e-4f);

    /* 2. Emergent speciation & Shannon entropy */
    eid_species_registry_t reg;
    TEST_ASSERT(eid_species_registry_init(&reg, 32U, 0.20f) == EID_OK);
    uint32_t s1 = eid_species_classify(&reg, &a, 0U, 0ULL);
    uint32_t s2 = eid_species_classify(&reg, &b, s1, 10ULL);
    TEST_ASSERT(s1 != s2);
    TEST_ASSERT(reg.records[1].divergence_dist > 0.0f);
    TEST_ASSERT(reg.records[1].dominant_gene < EID_GENE_COUNT);

    /* Lineage ring buffer multi-generation intrusive birth/death/children lookup */
    eid_lineage_log_t log;
    TEST_ASSERT(eid_lineage_log_init(&log, 64U) == EID_OK);
    eid_lineage_record_birth(&log, 10ULL, 0ULL, 0ULL, s1, 0U, 0ULL, &a, NULL);
    eid_lineage_record_birth(&log, 11ULL, 0ULL, 0ULL, s2, 0U, 0ULL, &b, NULL);
    eid_lineage_record_birth(&log, 12ULL, 10ULL, 11ULL, s1, 1U, 5ULL, &child, &a);
    eid_lineage_record_birth(&log, 15ULL, 12ULL, 0ULL, s1, 2U, 10ULL, &b, &child);
    eid_lineage_record_death(&log, 10ULL, 20ULL, EID_DEATH_PREDATION);

    const eid_lineage_entry_t* found_p = eid_lineage_find(&log, 10ULL);
    TEST_ASSERT(found_p != NULL && found_p->death_cause == EID_DEATH_PREDATION);
    const eid_lineage_entry_t* kids[4];
    TEST_ASSERT(eid_lineage_find_children(&log, 10ULL, kids, 4U) == 1U);
    TEST_ASSERT(kids[0]->id == 12ULL);
    TEST_ASSERT(kids[0]->mutated_gene < EID_GENE_COUNT);
    const eid_lineage_entry_t* grandkids[4];
    TEST_ASSERT(eid_lineage_find_children(&log, 12ULL, grandkids, 4U) == 1U);
    TEST_ASSERT(grandkids[0]->id == 15ULL);
    eid_lineage_log_destroy(&log);

    eid_organism_store_t store;
    TEST_ASSERT(eid_organism_store_init(&store, 16U) == EID_OK);
    eid_spawn_params_t sp = {0};
    sp.initial_energy = 50.0f;
    sp.genome = &a;
    sp.species_id = s1;
    (void)eid_organism_spawn(&store, &sp);
    sp.genome = &b;
    sp.species_id = s2;
    (void)eid_organism_spawn(&store, &sp);

    TEST_ASSERT(eid_species_update_counts(&reg, &store, 10ULL) == 2U);
    float H = eid_analytics_shannon_entropy(&reg);
    /* Two equal species => H = ln(2) ~= 0.693147 */
    TEST_ASSERT_NEAR(H, 0.693147f, 1e-4f);

    /* 3. Pearson correlation */
    float xs[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    float ys[4] = {2.0f, 4.0f, 6.0f, 8.0f};
    TEST_ASSERT_NEAR(eid_analytics_pearson_r(xs, ys, 4U), 1.0f, 1e-5f);

    /* 4. Render snapshot packing & camera round-trip */
    eid_render_snapshot_t snap;
    TEST_ASSERT(eid_render_snapshot_init(&snap, 16U) == EID_OK);
    uint32_t count = eid_render_snapshot_build(&snap, &store, 10ULL, EID_VIS_SPECIES);
    TEST_ASSERT(count == 2U);
    eid_render_snapshot_destroy(&snap);

    eid_camera_t cam;
    eid_camera_init(&cam, 512.0f, 512.0f, 1280.0f, 720.0f);
    eid_vec2_t scr = eid_camera_world_to_screen(&cam, 123.0f, 456.0f);
    eid_vec2_t wrd = eid_camera_screen_to_world(&cam, scr.x, scr.y);
    TEST_ASSERT_NEAR(wrd.x, 123.0f, 1e-3f);
    TEST_ASSERT_NEAR(wrd.y, 456.0f, 1e-3f);

    eid_organism_store_destroy(&store);
    eid_species_registry_destroy(&reg);

    TEST_RETURN();
}
