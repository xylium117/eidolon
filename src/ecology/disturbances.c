#include "eidolon/ecology/disturbances.h"

#include <math.h>

static float clamp01(float v) {
    if (v < 0.0f) return 0.0f;
    if (v > 1.0f) return 1.0f;
    return v;
}

void eid_disturbance_apply(
    eid_simulation_t* sim,
    eid_disturbance_type_t type,
    float magnitude
) {
    if (!sim) return;
    eid_world_t* w = &sim->world;
    float max_n = w->config.max_cell_nutrient;

    switch (type) {
        case EID_DISTURB_RESOURCE_COLLAPSE: {
            float retain = 1.0f - clamp01(magnitude);
            for (uint32_t i = 0; i < w->cell_count; ++i) {
                w->nutrients[i] *= retain;
            }
            (void)eid_world_recompute_total_nutrients(w);
            break;
        }
        case EID_DISTURB_NUTRIENT_INFLUX: {
            float add = max_n * clamp01(magnitude);
            for (uint32_t i = 0; i < w->cell_count; ++i) {
                float next = w->nutrients[i] + add;
                w->nutrients[i] = (next > max_n) ? max_n : next;
            }
            (void)eid_world_recompute_total_nutrients(w);
            break;
        }
        case EID_DISTURB_TEMP_SHIFT:
            for (uint32_t i = 0; i < w->cell_count; ++i) {
                w->temperature[i] += magnitude;
            }
            break;
    }
}

bool eid_ecology_resolve_predation(
    eid_simulation_t* sim,
    uint32_t pred_i,
    uint32_t prey_i,
    float dt
) {
    eid_organism_store_t* o = &sim->organisms;
    if (!o->pool.alive[pred_i] || !o->pool.alive[prey_i] || pred_i == prey_i) {
        return false;
    }

    float food_pref = o->genomes[pred_i].genes[EID_GENE_FOOD_PREFERENCE];
    if (food_pref < 0.45f) {
        return false; /* Herbivore */
    }

    float pred_mass = o->mass[pred_i];
    float prey_mass = o->mass[prey_i];
    if (pred_mass < prey_mass * 0.70f) {
        return false; /* Too small to subdue target */
    }

    /* Attack energy cost ensures failed hunts carry a real penalty. */
    float attack_cost = (2.5f + 1.5f * pred_mass) * dt;
    o->energy[pred_i] -= attack_cost;

    float aggr = o->genomes[pred_i].genes[EID_GENE_AGGRESSION];
    float fear = o->genomes[prey_i].genes[EID_GENE_FEAR_RESPONSE];
    float size_ratio = pred_mass / (pred_mass + prey_mass);
    float capture_prob = clamp01(size_ratio * (0.45f + 0.55f * aggr) * (1.0f - 0.35f * fear));

    if (eid_rng_float01(&sim->rng.events) > capture_prob) {
        return false;
    }

    float gain = (20.0f + o->energy[prey_i] * 0.55f) * (0.60f + 0.40f * food_pref);
    o->energy[pred_i] += gain;
    if (o->energy[pred_i] > o->max_energy[pred_i]) {
        o->energy[pred_i] = o->max_energy[pred_i];
    }

    eid_handle_t prey_h;
    prey_h.index = prey_i;
    prey_h.generation = o->pool.generations[prey_i];
    return eid_organism_kill(o, prey_h);
}
