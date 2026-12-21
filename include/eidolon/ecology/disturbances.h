#ifndef EIDOLON_ECOLOGY_DISTURBANCES_H
#define EIDOLON_ECOLOGY_DISTURBANCES_H

#include "eidolon/core/simulation.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_disturbance_type {
    EID_DISTURB_RESOURCE_COLLAPSE = 0,
    EID_DISTURB_NUTRIENT_INFLUX = 1,
    EID_DISTURB_TEMP_SHIFT = 2
} eid_disturbance_type_t;

/**
 * Applies a configurable ecological disturbance to the live world.
 * magnitude interpretation:
 *   RESOURCE_COLLAPSE: fraction [0, 1] of nutrients removed (e.g. 0.7 removes 70%)
 *   NUTRIENT_INFLUX:   fraction [0, 1] of max_cell_nutrient added globally
 *   TEMP_SHIFT:        degrees offset added uniformly to temperature field
 */
void eid_disturbance_apply(eid_simulation_t* sim, eid_disturbance_type_t type, float magnitude);

/**
 * Resolves a single predator-prey interaction attempt.
 * Returns true if predation succeeded and prey should be killed.
 */
bool eid_ecology_resolve_predation(eid_simulation_t* sim, uint32_t predator_idx, uint32_t prey_idx,
                                   float dt);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_ECOLOGY_DISTURBANCES_H */
