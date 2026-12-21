#include "eidolon/ecology/disturbances.h"

#include <math.h>

static float clamp01(float v) {
    if (v < 0.0f)
        return 0.0f;
    if (v > 1.0f)
        return 1.0f;
    return v;
}

void eid_disturbance_apply(eid_simulation_t* sim, eid_disturbance_type_t type, float magnitude) {
    if (!sim)
        return;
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

bool eid_ecology_resolve_predation(eid_simulation_t* sim, uint32_t pred_i, uint32_t prey_i,
                                   float dt) {
    eid_organism_store_t* o = &sim->organisms;
    if (!o->pool.alive[pred_i] || !o->pool.alive[prey_i] || pred_i == prey_i) {
        return false;
    }

    float food_pref = o->genomes[pred_i].genes[EID_GENE_FOOD_PREFERENCE];
    if (food_pref < 0.50f) {
        return false; /* Non-predator */
    }

    /* Satiated or cooling-down predator will not waste energy hunting. */
    if (o->hunt_cooldown[pred_i] > 0.0f) {
        return false;
    }
    float gut_cap = 18.0f * o->body_size[pred_i];
    if (o->gut_food[pred_i] >= gut_cap) {
        return false;
    }

    float pred_mass = o->mass[pred_i];
    float prey_mass = o->mass[prey_i];
    if (pred_mass < prey_mass * 0.75f) {
        return false;
    }

    float attack_cost = (2.2f + 1.2f * pred_mass) * dt;
    o->energy[pred_i] -= attack_cost;

    float aggr = o->genomes[pred_i].genes[EID_GENE_AGGRESSION];
    float pred_venom = o->genomes[pred_i].genes[EID_GENE_VENOM];
    float fear = o->genomes[prey_i].genes[EID_GENE_FEAR_RESPONSE];
    float armor = clamp01(o->genomes[prey_i].genes[EID_GENE_ARMOR] + o->induced_armor[prey_i]);
    float prey_venom = o->genomes[prey_i].genes[EID_GENE_VENOM];
    float size_ratio = pred_mass / (pred_mass + prey_mass);

    /* Holling Type III sigmoid functional response during live simulation ticks */
    float holling3 = 1.0f;
    if (sim->timestep.tick > 0ULL) {
        uint32_t prey_u = (sim->stats.population > sim->stats.predator_count)
                              ? (sim->stats.population - sim->stats.predator_count)
                              : 0U;
        float h_cnt = (float)prey_u;
        float ref_k = 240.0f;
        holling3 = (h_cnt * h_cnt) / (h_cnt * h_cnt + ref_k * ref_k + 1.0f);
    }

    float capture_prob = clamp01(size_ratio * (0.50f + 0.45f * aggr) * (1.0f + 0.30f * pred_venom) *
                                 (1.0f - 0.30f * fear) * (1.0f - 0.45f * armor) *
                                 (1.0f - 0.30f * prey_venom) * holling3);

    if (eid_rng_float01(&sim->rng.events) > capture_prob) {
        return false;
    }

    /* Captured biomass enters predator gut + leaves carrion; 3.2s handling cooldown */
    float meat_units =
        (1.55f * prey_mass + o->energy[prey_i] * 0.04f) * (0.70f + 0.30f * food_pref);
    o->gut_food[pred_i] += meat_units;
    o->hunt_cooldown[pred_i] = 3.2f;
    if (sim->config.recycling_enabled) {
        eid_world_deposit_carrion(&sim->world, o->pos_x[prey_i], o->pos_y[prey_i],
                                  meat_units * 0.40f);
    }

    eid_handle_t prey_h;
    prey_h.index = prey_i;
    prey_h.generation = o->pool.generations[prey_i];
    uint64_t prey_id = o->id[prey_i];
    uint32_t prey_sp = o->species_id[prey_i];
    uint32_t pred_sp = o->species_id[pred_i];
    float px = o->pos_x[pred_i], py = o->pos_y[pred_i];
    float qx = o->pos_x[prey_i], qy = o->pos_y[prey_i];
    if (eid_organism_kill(o, prey_h)) {
        eid_lineage_record_death(&sim->lineage, prey_id, sim->timestep.tick, EID_DEATH_PREDATION);
        eid_food_web_record(&sim->food_web, pred_sp, prey_sp, EID_REL_PREDATION, px, py, qx, qy);
        return true;
    }
    return false;
}
