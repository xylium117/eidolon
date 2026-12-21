#include "eidolon/core/allocator.h"
#include "eidolon/core/entity.h"
#include "test_common.h"
#include <stdint.h>

int main(void) {
    /* 1. Arena allocation, alignment, overflow safety, and reset */
    eid_arena_t arena;
    TEST_ASSERT(eid_arena_init(&arena, 256) == EID_OK);
    void* p1 = eid_arena_alloc_aligned(&arena, 13, 16);
    void* p2 = eid_arena_alloc_aligned(&arena, 32, 32);
    TEST_ASSERT(p1 != NULL);
    TEST_ASSERT(p2 != NULL);
    TEST_ASSERT(((uintptr_t)p1 % 16U) == 0U);
    TEST_ASSERT(((uintptr_t)p2 % 32U) == 0U);
    TEST_ASSERT(eid_arena_alloc_aligned(&arena, 512, 16) == NULL);
    eid_arena_reset(&arena);
    TEST_ASSERT(arena.offset == 0U);
    TEST_ASSERT(arena.peak_offset >= 64U);
    eid_arena_destroy(&arena);

    /* 2. Generational entity pool stale handle detection */
    eid_entity_pool_t pool;
    TEST_ASSERT(eid_entity_pool_init(&pool, 4) == EID_OK);
    eid_handle_t h0 = eid_entity_pool_alloc(&pool);
    eid_handle_t h1 = eid_entity_pool_alloc(&pool);
    eid_handle_t h2 = eid_entity_pool_alloc(&pool);
    eid_handle_t h3 = eid_entity_pool_alloc(&pool);
    TEST_ASSERT(eid_entity_pool_is_valid(&pool, h0));
    TEST_ASSERT(eid_entity_pool_is_valid(&pool, h3));
    /* Pool is full */
    eid_handle_t overflow = eid_entity_pool_alloc(&pool);
    TEST_ASSERT(overflow.index == EIDOLON_INVALID_INDEX);

    TEST_ASSERT(eid_entity_pool_free(&pool, h1));
    TEST_ASSERT(!eid_entity_pool_is_valid(&pool, h1));
    TEST_ASSERT(!eid_entity_pool_free(&pool, h1)); /* Double free rejected */

    eid_handle_t h1_new = eid_entity_pool_alloc(&pool);
    TEST_ASSERT(h1_new.index == h1.index);
    TEST_ASSERT(h1_new.generation != h1.generation);
    TEST_ASSERT(!eid_entity_pool_is_valid(&pool, h1));
    TEST_ASSERT(eid_entity_pool_is_valid(&pool, h1_new));
    TEST_ASSERT(pool.alive_count == 4U);

    (void)h0;
    (void)h2;
    eid_entity_pool_destroy(&pool);

    TEST_RETURN();
}
