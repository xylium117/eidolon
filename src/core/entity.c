#include "eidolon/core/entity.h"

#include <stdlib.h>
#include <string.h>

eid_status_t eid_entity_pool_init(eid_entity_pool_t* pool, uint32_t capacity) {
    if (!pool || capacity == 0 || capacity == EIDOLON_INVALID_INDEX) {
        return EID_ERR_INVALID_ARG;
    }
    memset(pool, 0, sizeof(*pool));

    pool->generations = (uint32_t*)calloc(capacity, sizeof(uint32_t));
    pool->alive = (uint8_t*)calloc(capacity, sizeof(uint8_t));
    pool->free_list = (uint32_t*)malloc(capacity * sizeof(uint32_t));
    if (!pool->generations || !pool->alive || !pool->free_list) {
        eid_entity_pool_destroy(pool);
        return EID_ERR_OUT_OF_MEMORY;
    }

    pool->capacity = capacity;
    pool->alive_count = 0;
    pool->free_count = capacity;

    /* Fill free list in reverse so index 0 is popped first. */
    for (uint32_t i = 0; i < capacity; ++i) {
        pool->generations[i] = 1U;
        pool->free_list[i] = capacity - 1U - i;
    }
    return EID_OK;
}

void eid_entity_pool_destroy(eid_entity_pool_t* pool) {
    if (!pool) {
        return;
    }
    free(pool->generations);
    free(pool->alive);
    free(pool->free_list);
    memset(pool, 0, sizeof(*pool));
}

void eid_entity_pool_reset(eid_entity_pool_t* pool) {
    if (!pool || !pool->generations || !pool->alive || !pool->free_list) {
        return;
    }
    memset(pool->alive, 0, pool->capacity * sizeof(uint8_t));
    pool->alive_count = 0;
    pool->free_count = pool->capacity;
    for (uint32_t i = 0; i < pool->capacity; ++i) {
        pool->generations[i] = 1U;
        pool->free_list[i] = pool->capacity - 1U - i;
    }
}

eid_handle_t eid_entity_pool_alloc(eid_entity_pool_t* pool) {
    if (!pool || pool->free_count == 0) {
        return eid_handle_invalid();
    }
    uint32_t index = pool->free_list[--pool->free_count];
    pool->alive[index] = 1U;
    pool->alive_count += 1U;

    eid_handle_t handle;
    handle.index = index;
    handle.generation = pool->generations[index];
    return handle;
}

bool eid_entity_pool_free(eid_entity_pool_t* pool, eid_handle_t handle) {
    if (!eid_entity_pool_is_valid(pool, handle)) {
        return false;
    }
    pool->alive[handle.index] = 0U;
    pool->generations[handle.index] += 1U;
    if (pool->generations[handle.index] == 0U) {
        /* Skip generation 0 so invalid handle never accidentally matches. */
        pool->generations[handle.index] = 1U;
    }
    pool->free_list[pool->free_count++] = handle.index;
    pool->alive_count -= 1U;
    return true;
}

bool eid_entity_pool_is_valid(const eid_entity_pool_t* pool, eid_handle_t handle) {
    if (!pool || handle.index >= pool->capacity || handle.generation == 0U) {
        return false;
    }
    return pool->alive[handle.index] != 0U &&
           pool->generations[handle.index] == handle.generation;
}
