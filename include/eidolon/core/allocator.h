#ifndef EIDOLON_CORE_ALLOCATOR_H
#define EIDOLON_CORE_ALLOCATOR_H

#include <stddef.h>
#include <stdint.h>
#include "eidolon/core/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_mem_stats {
    size_t current_bytes;
    size_t peak_bytes;
    size_t allocation_count;
} eid_mem_stats_t;

/**
 * Simple linear arena allocator for phase/startup allocations.
 */
typedef struct eid_arena {
    uint8_t* buffer;
    size_t capacity;
    size_t offset;
    size_t peak_offset;
    bool owns_buffer;
} eid_arena_t;

eid_status_t eid_arena_init(eid_arena_t* arena, size_t capacity_bytes);
void eid_arena_destroy(eid_arena_t* arena);
void eid_arena_reset(eid_arena_t* arena);
void* eid_arena_alloc_aligned(eid_arena_t* arena, size_t size, size_t alignment);
void* eid_arena_calloc(eid_arena_t* arena, size_t count, size_t elem_size, size_t alignment);

void* eid_aligned_alloc(size_t size, size_t alignment, eid_mem_stats_t* stats);
void eid_aligned_free(void* ptr, size_t size, eid_mem_stats_t* stats);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_ALLOCATOR_H */
