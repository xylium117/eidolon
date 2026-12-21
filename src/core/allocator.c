#include "eidolon/core/allocator.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <malloc.h>
#endif

const char* eid_status_str(eid_status_t status) {
    switch (status) {
        case EID_OK:
            return "OK";
        case EID_ERR_INVALID_ARG:
            return "INVALID_ARGUMENT";
        case EID_ERR_OUT_OF_MEMORY:
            return "OUT_OF_MEMORY";
        case EID_ERR_CAPACITY_EXCEEDED:
            return "CAPACITY_EXCEEDED";
        case EID_ERR_IO:
            return "IO_ERROR";
        case EID_ERR_NUMERIC:
            return "NUMERIC_ERROR";
        default:
            return "UNKNOWN_ERROR";
    }
}

static size_t align_up(size_t value, size_t alignment) {
    if (alignment == 0) {
        return value;
    }
    size_t mask = alignment - 1U;
    return (value + mask) & ~mask;
}

static bool is_power_of_two(size_t x) {
    return x != 0 && (x & (x - 1U)) == 0;
}

eid_status_t eid_arena_init(eid_arena_t* arena, size_t capacity_bytes) {
    if (!arena || capacity_bytes == 0) {
        return EID_ERR_INVALID_ARG;
    }
    memset(arena, 0, sizeof(*arena));
    arena->buffer = (uint8_t*)eid_aligned_alloc(capacity_bytes, 64, NULL);
    if (!arena->buffer) {
        return EID_ERR_OUT_OF_MEMORY;
    }
    arena->capacity = capacity_bytes;
    arena->owns_buffer = true;
    return EID_OK;
}

void eid_arena_destroy(eid_arena_t* arena) {
    if (!arena) {
        return;
    }
    if (arena->owns_buffer && arena->buffer) {
        eid_aligned_free(arena->buffer, arena->capacity, NULL);
    }
    memset(arena, 0, sizeof(*arena));
}

void eid_arena_reset(eid_arena_t* arena) {
    if (!arena) {
        return;
    }
    arena->offset = 0;
}

void* eid_arena_alloc_aligned(eid_arena_t* arena, size_t size, size_t alignment) {
    if (!arena || !arena->buffer || size == 0 || !is_power_of_two(alignment)) {
        return NULL;
    }
    size_t aligned_offset = align_up(arena->offset, alignment);
    if (aligned_offset < arena->offset || size > arena->capacity - aligned_offset) {
        return NULL;
    }
    void* ptr = arena->buffer + aligned_offset;
    arena->offset = aligned_offset + size;
    if (arena->offset > arena->peak_offset) {
        arena->peak_offset = arena->offset;
    }
    return ptr;
}

void* eid_arena_calloc(eid_arena_t* arena, size_t count, size_t elem_size, size_t alignment) {
    if (elem_size != 0 && count > SIZE_MAX / elem_size) {
        return NULL;
    }
    size_t total = count * elem_size;
    void* ptr = eid_arena_alloc_aligned(arena, total, alignment);
    if (ptr) {
        memset(ptr, 0, total);
    }
    return ptr;
}

void* eid_aligned_alloc(size_t size, size_t alignment, eid_mem_stats_t* stats) {
    if (size == 0 || !is_power_of_two(alignment)) {
        return NULL;
    }
    if (alignment < sizeof(void*)) {
        alignment = sizeof(void*);
    }

    void* ptr = NULL;
#if defined(_WIN32)
    ptr = _aligned_malloc(size, alignment);
#else
    size_t rounded = align_up(size, alignment);
    ptr = aligned_alloc(alignment, rounded);
#endif
    if (ptr && stats) {
        stats->current_bytes += size;
        if (stats->current_bytes > stats->peak_bytes) {
            stats->peak_bytes = stats->current_bytes;
        }
        stats->allocation_count += 1;
    }
    return ptr;
}

void eid_aligned_free(void* ptr, size_t size, eid_mem_stats_t* stats) {
    if (!ptr) {
        return;
    }
#if defined(_WIN32)
    _aligned_free(ptr);
#else
    free(ptr);
#endif
    if (stats) {
        if (stats->current_bytes >= size) {
            stats->current_bytes -= size;
        } else {
            stats->current_bytes = 0;
        }
    }
}
