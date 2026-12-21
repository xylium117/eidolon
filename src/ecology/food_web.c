#include "eidolon/ecology/food_web.h"

#include <string.h>

void eid_food_web_reset(eid_food_web_t* web) {
    if (!web)
        return;
    memset(web, 0, sizeof(*web));
}

void eid_food_web_begin_tick(eid_food_web_t* web) {
    if (!web)
        return;
    web->arc_count = 0U;

    uint32_t write = 0U;
    for (uint32_t i = 0; i < web->edge_count; ++i) {
        web->edges[i].strength *= 0.992f;
        if (web->edges[i].strength >= 0.02f) {
            if (write != i) {
                web->edges[write] = web->edges[i];
            }
            write += 1U;
        }
    }
    web->edge_count = write;
}

void eid_food_web_record(eid_food_web_t* web, uint32_t src_species, uint32_t dst_species,
                         eid_rel_type_t type, float x1, float y1, float x2, float y2) {
    if (!web || src_species == 0U || dst_species == 0U || src_species == dst_species) {
        return;
    }

    if (web->arc_count < EID_FOOD_WEB_MAX_ARCS) {
        eid_rel_arc_t* a = &web->arcs[web->arc_count++];
        a->x1 = x1;
        a->y1 = y1;
        a->x2 = x2;
        a->y2 = y2;
        a->type = (uint8_t)type;
    }

    for (uint32_t i = 0; i < web->edge_count; ++i) {
        eid_rel_edge_t* e = &web->edges[i];
        if (e->src_species == src_species && e->dst_species == dst_species &&
            e->type == (uint8_t)type) {
            e->strength += 1.0f;
            if (e->strength > 60.0f)
                e->strength = 60.0f;
            e->events += 1U;
            return;
        }
    }

    if (web->edge_count < EID_FOOD_WEB_MAX_EDGES) {
        eid_rel_edge_t* e = &web->edges[web->edge_count++];
        e->src_species = src_species;
        e->dst_species = dst_species;
        e->type = (uint8_t)type;
        e->strength = 1.5f;
        e->events = 1U;
    }
}
