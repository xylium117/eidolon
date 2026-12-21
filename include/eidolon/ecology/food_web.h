#ifndef EIDOLON_ECOLOGY_FOOD_WEB_H
#define EIDOLON_ECOLOGY_FOOD_WEB_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EID_FOOD_WEB_MAX_EDGES 256U
#define EID_FOOD_WEB_MAX_ARCS  128U

typedef enum eid_rel_type {
    EID_REL_PREDATION  = 0,
    EID_REL_SYMBIOSIS  = 1,
    EID_REL_PARASITISM = 2
} eid_rel_type_t;

typedef struct eid_rel_edge {
    uint32_t src_species;
    uint32_t dst_species;
    uint8_t type;
    float strength;
    uint32_t events;
} eid_rel_edge_t;

typedef struct eid_rel_arc {
    float x1;
    float y1;
    float x2;
    float y2;
    uint8_t type;
} eid_rel_arc_t;

/**
 * Fixed-capacity pre-allocated ecological interaction graph and live spatial arc buffer.
 * Zero per-tick heap allocations.
 */
typedef struct eid_food_web {
    eid_rel_edge_t edges[EID_FOOD_WEB_MAX_EDGES];
    uint32_t edge_count;
    eid_rel_arc_t arcs[EID_FOOD_WEB_MAX_ARCS];
    uint32_t arc_count;
} eid_food_web_t;

void eid_food_web_reset(eid_food_web_t* web);
void eid_food_web_begin_tick(eid_food_web_t* web);
void eid_food_web_record(
    eid_food_web_t* web,
    uint32_t src_species,
    uint32_t dst_species,
    eid_rel_type_t type,
    float x1,
    float y1,
    float x2,
    float y2
);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_ECOLOGY_FOOD_WEB_H */
