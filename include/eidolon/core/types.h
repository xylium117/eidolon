#ifndef EIDOLON_CORE_TYPES_H
#define EIDOLON_CORE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EIDOLON_VERSION_MAJOR 0
#define EIDOLON_VERSION_MINOR 1
#define EIDOLON_VERSION_PATCH 0

#define EIDOLON_INVALID_INDEX UINT32_MAX
#define EIDOLON_INVALID_ID    UINT64_MAX

typedef enum eid_status {
    EID_OK = 0,
    EID_ERR_INVALID_ARG = -1,
    EID_ERR_OUT_OF_MEMORY = -2,
    EID_ERR_CAPACITY_EXCEEDED = -3,
    EID_ERR_IO = -4,
    EID_ERR_NUMERIC = -5
} eid_status_t;

typedef struct eid_vec2 {
    float x;
    float y;
} eid_vec2_t;

static inline eid_vec2_t eid_vec2_make(float x, float y) {
    eid_vec2_t v = {x, y};
    return v;
}

typedef enum eid_boundary_mode {
    EID_BOUNDARY_TOROIDAL = 0,
    EID_BOUNDARY_REFLECTIVE = 1,
    EID_BOUNDARY_BOUNDED = 2
} eid_boundary_mode_t;

typedef enum eid_behaviour_state {
    EID_BEHAV_WANDER = 0,
    EID_BEHAV_FORAGE = 1,
    EID_BEHAV_REST = 2,
    EID_BEHAV_REPRODUCE = 3
} eid_behaviour_state_t;

const char* eid_status_str(eid_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_TYPES_H */
