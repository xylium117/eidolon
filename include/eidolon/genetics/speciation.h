#ifndef EIDOLON_GENETICS_SPECIATION_H
#define EIDOLON_GENETICS_SPECIATION_H

#include <stdbool.h>
#include <stdint.h>
#include "eidolon/core/types.h"
#include "eidolon/genetics/genome.h"
#include "eidolon/organism/organism.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_species_record {
    uint32_t species_id;
    uint32_t parent_species_id;
    uint64_t origin_tick;
    uint64_t extinct_tick;
    uint32_t member_count;
    uint32_t peak_count;
    bool extinct;
    eid_genome_t representative;
} eid_species_record_t;

typedef struct eid_species_registry {
    eid_species_record_t* records;
    uint32_t capacity;
    uint32_t count;
    uint32_t active_count;
    uint32_t next_species_id;
    float distance_threshold;
} eid_species_registry_t;

eid_status_t eid_species_registry_init(
    eid_species_registry_t* reg,
    uint32_t max_species,
    float distance_threshold
);
void eid_species_registry_destroy(eid_species_registry_t* reg);
void eid_species_registry_reset(eid_species_registry_t* reg);

/**
 * Assigns an organism to its parent species if within distance_threshold,
 * otherwise matches an active species or spawns a new emergent species.
 */
uint32_t eid_species_classify(
    eid_species_registry_t* reg,
    const eid_genome_t* genome,
    uint32_t parent_species_id,
    uint64_t tick
);

/**
 * Recomputes active member counts and flags newly extinct species.
 */
uint32_t eid_species_update_counts(
    eid_species_registry_t* reg,
    const eid_organism_store_t* store,
    uint64_t tick
);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_GENETICS_SPECIATION_H */
