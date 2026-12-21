#include "eidolon/core/hash.h"

#include <string.h>

uint64_t eid_hash_bytes(uint64_t hash, const void* data, size_t len) {
    const uint8_t* bytes = (const uint8_t*)data;
    for (size_t i = 0; i < len; ++i) {
        hash ^= (uint64_t)bytes[i];
        hash *= EID_FNV1A_PRIME;
    }
    return hash;
}

uint64_t eid_hash_u64(uint64_t hash, uint64_t value) {
    return eid_hash_bytes(hash, &value, sizeof(value));
}

uint64_t eid_hash_u32(uint64_t hash, uint32_t value) {
    return eid_hash_bytes(hash, &value, sizeof(value));
}

uint64_t eid_hash_f32(uint64_t hash, float value) {
    /* Normalize -0.0f to +0.0f for canonical hashing. */
    if (value == 0.0f) {
        value = 0.0f;
    }
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return eid_hash_u32(hash, bits);
}
