#include "eidolon/genetics/genome.h"
#include "test_common.h"

int main(void) {
    eid_genome_t a, b;
    eid_genome_init_default(&a);
    eid_genome_init_default(&b);

    /* 1. Distance identity */
    TEST_ASSERT_NEAR(eid_genome_distance(&a, &b), 0.0f, 1e-6f);

    /* 2. Deterministic mutation & bounds clamping */
    eid_rng_t r1, r2;
    eid_rng_seed(&r1, 2026ULL, 3ULL);
    eid_rng_seed(&r2, 2026ULL, 3ULL);

    eid_mutation_params_t mp = eid_mutation_params_default();
    mp.global_prob_scale = 2.0f;
    mp.global_strength_scale = 2.0f;

    uint32_t m1 = 0U, m2 = 0U;
    for (int i = 0; i < 50; ++i) {
        m1 += eid_genome_mutate(&a, &mp, &r1);
        m2 += eid_genome_mutate(&b, &mp, &r2);
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            const eid_gene_spec_t* spec = eid_gene_spec_get((eid_gene_id_t)g);
            TEST_ASSERT(a.genes[g] == b.genes[g]);
            TEST_ASSERT(a.genes[g] >= spec->min_val && a.genes[g] <= spec->max_val);
        }
    }
    TEST_ASSERT(m1 == m2);
    TEST_ASSERT(m1 > 0U);

    /* 3. Symmetry and bounded distance */
    eid_genome_t c;
    eid_genome_init_default(&c);
    float d_ac = eid_genome_distance(&a, &c);
    float d_ca = eid_genome_distance(&c, &a);
    TEST_ASSERT_NEAR(d_ac, d_ca, 1e-6f);
    TEST_ASSERT(d_ac > 0.0f && d_ac <= 1.0f);

    TEST_RETURN();
}
