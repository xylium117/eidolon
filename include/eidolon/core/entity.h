#ifndef EIDOLON_CORE_ENTITY_H
#define EIDOLON_CORE_ENTITY_H

#include <stdbool.h>
#include <stdint.h>
#include "eidolon/core/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Generational handle preventing stale references when slots are recycled.
 */
typedef struct eid_handle {
    uint32_t index;
    uint32_t generation;
} eid_handle_t;

static inline eid_handle_t eid_handle_invalid(void) {
    eid_handle_t h = {EIDOLON_INVALID_INDEX, 0};
    return h;
}

static inline bool eid_handle_eq(eid_handle_t a, eid_handle_t b) {
    return a.index == b.index && a.generation == b.generation;
}

typedef struct eid_entity_pool {
    uint32_t capacity;
    uint32_t alive_count;
    uint32_t* generations;
    uint8_t* alive;
    uint32_t* free_list;
    uint32_t free_count;
} eid_entity_pool_t;

eid_status_t eid_entity_pool_init(eid_entity_pool_t* pool, uint32_t capacity);
void eid_entity_pool_destroy(eid_entity_pool_t* pool);
void eid_entity_pool_reset(eid_entity_pool_t* pool);

eid_handle_t eid_entity_pool_alloc(eid_entity_pool_t* pool);
bool eid_entity_pool_free(eid_entity_pool_t* pool, eid_handle_t handle);
bool eid_entity_pool_is_valid(const eid_entity_pool_t* pool, eid_handle_t handle);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_ENTITY_H */
