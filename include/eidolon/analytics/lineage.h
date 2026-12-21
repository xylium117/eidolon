#ifndef EIDOLON_ANALYTICS_LINEAGE_H
#define EIDOLON_ANALYTICS_LINEAGE_H

#include "eidolon/core/types.h"
#include "eidolon/genetics/genome.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum eid_death_cause {
    EID_DEATH_ALIVE = 0,
    EID_DEATH_STARVATION = 1,
    EID_DEATH_AGE = 2,
    EID_DEATH_PREDATION = 3,
    EID_DEATH_TOXICITY = 4,
    EID_DEATH_DISEASE = 5
} eid_death_cause_t;

typedef struct eid_lineage_entry {
    uint64_t id;
    uint64_t parent_a_id;
    uint64_t parent_b_id;
    uint64_t child_head; /* Intrusive linked list of direct offspring */
    uint64_t next_sibling;
    uint32_t species_id;
    uint32_t generation;
    uint64_t birth_tick;
    uint64_t death_tick;
    uint8_t death_cause;
    uint32_t mutated_gene;
    float mutated_delta;
    float food_pref;
    float armor;
    float body_size;
    float max_speed;
    float lifespan_gene;
    float optimal_temp;
    float aquatic;
} eid_lineage_entry_t;

/**
 * Fixed-capacity power-of-two ring buffer indexed directly by (organism_id & mask).
 * Zero per-tick heap allocations; O(1) pedigree lookup & O(children) subtree traversal.
 */
typedef struct eid_lineage_log {
    eid_lineage_entry_t* entries;
    uint32_t capacity;
    uint32_t mask;
    uint64_t total_recorded;
} eid_lineage_log_t;

eid_status_t eid_lineage_log_init(eid_lineage_log_t* log, uint32_t capacity_pow2);
void eid_lineage_log_destroy(eid_lineage_log_t* log);
void eid_lineage_log_reset(eid_lineage_log_t* log);

void eid_lineage_record_birth(eid_lineage_log_t* log, uint64_t id, uint64_t parent_a_id,
                              uint64_t parent_b_id, uint32_t species_id, uint32_t generation,
                              uint64_t birth_tick, const eid_genome_t* genome,
                              const eid_genome_t* parent_genome);

void eid_lineage_record_death(eid_lineage_log_t* log, uint64_t id, uint64_t death_tick,
                              eid_death_cause_t cause);

const eid_lineage_entry_t* eid_lineage_find(const eid_lineage_log_t* log, uint64_t id);

uint32_t eid_lineage_find_children(const eid_lineage_log_t* log, uint64_t parent_id,
                                   const eid_lineage_entry_t** out_children, uint32_t max_out);

const char* eid_death_cause_str(uint8_t cause);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_ANALYTICS_LINEAGE_H */
