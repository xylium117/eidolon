#include "eidolon/genetics/genome.h"

#include <math.h>
#include <stddef.h>

static const eid_gene_spec_t EID_GENE_SPECS[EID_GENE_COUNT] = {
    /* name,                   min,    max,     default,  weight */
    {"max_speed",              5.0f,   80.0f,   32.0f,    1.0f},
    {"acceleration",          10.0f,  150.0f,   65.0f,    0.8f},
    {"body_size",              0.5f,    3.0f,    1.0f,    1.2f},
    {"metabolic_efficiency",   0.5f,    2.0f,    1.0f,    1.2f},
    {"sensory_radius",         8.0f,  120.0f,   40.0f,    1.0f},
    {"food_preference",        0.0f,    1.0f,    0.15f,   1.6f},
    {"temp_tolerance",         3.0f,   24.0f,   10.0f,    0.9f},
    {"toxicity_resistance",    0.0f,    1.0f,    0.20f,   0.9f},
    {"repro_threshold",       45.0f,  250.0f,  110.0f,    1.0f},
    {"mutation_prob",          0.005f,  0.30f,   0.06f,   0.6f},
    {"mutation_strength",      0.01f,   0.35f,   0.08f,   0.6f},
    {"lifespan",              80.0f,  800.0f,  280.0f,    0.9f},
    {"aggression",             0.0f,    1.0f,    0.25f,   1.0f},
    {"fear_response",          0.0f,    1.0f,    0.50f,   0.9f},
    {"exploration",            0.0f,    1.0f,    0.45f,   0.7f},
    {"social_attraction",      0.0f,    1.0f,    0.25f,   0.7f},
    {"chem_signalling",        0.0f,    1.0f,    0.35f,   0.8f},
    {"resource_storage",       0.6f,    2.0f,    1.0f,    0.9f},
    {"optimal_temp",           4.0f,   36.0f,   20.0f,    1.4f},
    {"armor",                  0.0f,    1.0f,    0.15f,   1.0f},
    {"camouflage",             0.0f,    1.0f,    0.20f,   1.0f},
    {"immunity_locus",         0.0f,    1.0f,    0.50f,   0.6f},
    {"detritivory",            0.0f,    1.0f,    0.15f,   1.3f},
    {"growth_rate",            0.2f,    1.0f,    0.55f,   0.8f},
    {"symbiosis",              0.0f,    1.0f,    0.20f,   1.1f},
    {"parasitism",             0.0f,    1.0f,    0.10f,   1.1f},
    {"aquatic",                0.0f,    1.0f,    0.20f,   1.5f},
    {"venom",                  0.0f,    1.0f,    0.10f,   0.9f},
    {"parental_care",          0.0f,    1.0f,    0.40f,   0.8f},
    {"segments",               1.0f,    5.0f,    2.00f,   0.8f},
    {"fin_size",               0.0f,    1.0f,    0.35f,   0.9f},
    {"fov_angle",              0.25f,   1.0f,    0.65f,   0.8f},
    {"activity_phase",         0.0f,    1.0f,    0.50f,   0.9f}
};

static float clamp_f32(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

const eid_gene_spec_t* eid_gene_spec_get(eid_gene_id_t id) {
    if ((int)id < 0 || id >= EID_GENE_COUNT) return NULL;
    return &EID_GENE_SPECS[id];
}

eid_mutation_params_t eid_mutation_params_default(void) {
    eid_mutation_params_t p;
    p.global_prob_scale = 1.0f;
    p.global_strength_scale = 1.0f;
    p.rare_large_prob = 0.02f;
    p.rare_large_scale = 3.5f;
    return p;
}

void eid_genome_init_default(eid_genome_t* genome) {
    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        genome->genes[i] = EID_GENE_SPECS[i].default_val;
    }
}

void eid_genome_init_random(eid_genome_t* genome, eid_rng_t* rng) {
    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        const eid_gene_spec_t* spec = &EID_GENE_SPECS[i];
        float span = spec->max_val - spec->min_val;
        float val = eid_rng_gaussian(rng, spec->default_val, span * 0.14f);
        genome->genes[i] = clamp_f32(val, spec->min_val, spec->max_val);
    }
    /* Uniformly distribute immune locus so initial population has MHC diversity. */
    genome->genes[EID_GENE_IMMUNITY_LOCUS] = eid_rng_float01(rng);
}

void eid_genome_clamp(eid_genome_t* genome) {
    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        const eid_gene_spec_t* spec = &EID_GENE_SPECS[i];
        genome->genes[i] = clamp_f32(genome->genes[i], spec->min_val, spec->max_val);
    }
}

float eid_genome_normalize_gene(eid_gene_id_t id, float value) {
    const eid_gene_spec_t* spec = eid_gene_spec_get(id);
    if (!spec) return 0.0f;
    float span = spec->max_val - spec->min_val;
    if (span <= 0.0f) return 0.0f;
    return clamp_f32((value - spec->min_val) / span, 0.0f, 1.0f);
}

void eid_genome_crossover(
    const eid_genome_t* parent_a,
    const eid_genome_t* parent_b,
    eid_genome_t* child,
    eid_crossover_mode_t mode,
    float weight_a,
    eid_rng_t* rng
) {
    if (!parent_a || !parent_b || !child) return;
    switch (mode) {
        case EID_CROSSOVER_SINGLE_POINT: {
            uint32_t split = rng ? (1U + eid_rng_bounded_u32(rng, EID_GENE_COUNT - 1U))
                                 : (EID_GENE_COUNT / 2U);
            for (uint32_t i = 0; i < EID_GENE_COUNT; ++i) {
                child->genes[i] = (i < split) ? parent_a->genes[i] : parent_b->genes[i];
            }
            break;
        }
        case EID_CROSSOVER_UNIFORM:
            for (int i = 0; i < EID_GENE_COUNT; ++i) {
                bool take_a = rng ? (eid_rng_float01(rng) < 0.5f) : ((i & 1) == 0);
                child->genes[i] = take_a ? parent_a->genes[i] : parent_b->genes[i];
            }
            break;
        case EID_CROSSOVER_WEIGHTED:
        default: {
            float wa = clamp_f32(weight_a, 0.0f, 1.0f);
            float wb = 1.0f - wa;
            for (int i = 0; i < EID_GENE_COUNT; ++i) {
                child->genes[i] = wa * parent_a->genes[i] + wb * parent_b->genes[i];
            }
            break;
        }
    }
    eid_genome_clamp(child);
}

uint32_t eid_genome_mutate(
    eid_genome_t* genome,
    const eid_mutation_params_t* params,
    eid_rng_t* rng
) {
    float prob_scale = params ? params->global_prob_scale : 1.0f;
    float str_scale = params ? params->global_strength_scale : 1.0f;
    float rare_prob = params ? params->rare_large_prob : 0.0f;
    float rare_scale = params ? params->rare_large_scale : 1.0f;

    float base_prob = clamp_f32(genome->genes[EID_GENE_MUTATION_PROB] * prob_scale, 0.0f, 1.0f);
    float base_str = genome->genes[EID_GENE_MUTATION_STRENGTH] * str_scale;
    uint32_t mutated = 0U;

    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        if (eid_rng_float01(rng) < base_prob) {
            const eid_gene_spec_t* spec = &EID_GENE_SPECS[i];
            float span = spec->max_val - spec->min_val;
            float sigma = span * base_str;
            if (eid_rng_float01(rng) < rare_prob) {
                sigma *= rare_scale;
            }
            float delta = eid_rng_gaussian(rng, 0.0f, sigma);
            genome->genes[i] = clamp_f32(genome->genes[i] + delta, spec->min_val, spec->max_val);
            mutated += 1U;
        }
    }
    return mutated;
}

float eid_genome_distance(const eid_genome_t* a, const eid_genome_t* b) {
    float sum_w = 0.0f;
    float sum_wd2 = 0.0f;
    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        float w = EID_GENE_SPECS[i].weight;
        float na = eid_genome_normalize_gene((eid_gene_id_t)i, a->genes[i]);
        float nb = eid_genome_normalize_gene((eid_gene_id_t)i, b->genes[i]);
        float d = na - nb;
        sum_wd2 += w * d * d;
        sum_w += w;
    }
    if (sum_w <= 0.0f) return 0.0f;
    return sqrtf(sum_wd2 / sum_w);
}

void eid_diploid_from_haploid(eid_diploid_genome_t* dip, const eid_genome_t* g) {
    dip->allele_a = *g;
    dip->allele_b = *g;
}

void eid_diploid_express(const eid_diploid_genome_t* dip, eid_genome_t* out_phenotype) {
    for (int i = 0; i < EID_GENE_COUNT; ++i) {
        out_phenotype->genes[i] = 0.5f * (dip->allele_a.genes[i] + dip->allele_b.genes[i]);
    }
    eid_genome_clamp(out_phenotype);
}

void eid_diploid_meiosis_gamete(
    const eid_diploid_genome_t* dip,
    eid_genome_t* out_gamete,
    eid_rng_t* rng
) {
    /* Independent assortment + crossover between homologous chromosomes. */
    eid_genome_crossover(&dip->allele_a, &dip->allele_b, out_gamete, EID_CROSSOVER_UNIFORM, 0.5f, rng);
}

uint32_t eid_diploid_reproduce(
    const eid_diploid_genome_t* parent_a,
    const eid_diploid_genome_t* parent_b,
    eid_diploid_genome_t* out_child,
    const eid_mutation_params_t* mut_params,
    bool mutate,
    eid_rng_t* rng
) {
    eid_diploid_meiosis_gamete(parent_a, &out_child->allele_a, rng);
    eid_diploid_meiosis_gamete(parent_b, &out_child->allele_b, rng);
    uint32_t muts = 0U;
    if (mutate) {
        muts += eid_genome_mutate(&out_child->allele_a, mut_params, rng);
        muts += eid_genome_mutate(&out_child->allele_b, mut_params, rng);
    }
    return muts;
}
