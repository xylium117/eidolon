#ifndef EIDOLON_CORE_HASH_H
#define EIDOLON_CORE_HASH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EID_FNV1A_OFFSET 14695981039346656037ULL
#define EID_FNV1A_PRIME  1099511628211ULL

uint64_t eid_hash_bytes(uint64_t hash, const void* data, size_t len);
uint64_t eid_hash_u64(uint64_t hash, uint64_t value);
uint64_t eid_hash_u32(uint64_t hash, uint32_t value);
uint64_t eid_hash_f32(uint64_t hash, float value);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_CORE_HASH_H */
