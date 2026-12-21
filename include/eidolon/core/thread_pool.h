#ifndef EIDOLON_CORE_THREAD_POOL_H
#define EIDOLON_CORE_THREAD_POOL_H

#include "eidolon/core/types.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*eid_range_fn)(uint32_t start, uint32_t end, void* user_data);

typedef struct eid_thread_pool eid_thread_pool_t;

/**
 * Creates a worker pool with `num_threads` background workers.
 * If num_threads <= 1, returns NULL and eid_thread_pool_parallel_for runs inline.
 */
eid_thread_pool_t* eid_thread_pool_create(uint32_t num_threads);
void eid_thread_pool_destroy(eid_thread_pool_t* pool);
uint32_t eid_thread_pool_size(const eid_thread_pool_t* pool);
uint32_t eid_hardware_concurrency(void);

/**
 * Splits [0, count) into contiguous chunks and executes fn(start, end, user_data)
 * across the worker pool, blocking until all chunks finish.
 * If pool is NULL or count is small, executes deterministically on the calling thread.
 */
void eid_thread_pool_parallel_for(eid_thread_pool_t* pool, uint32_t count, uint32_t min_chunk,
                                  eid_range_fn fn, void* user_data);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_THREAD_POOL_H */
