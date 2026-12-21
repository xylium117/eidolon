#include "eidolon/analytics/lineage.h"

#include <stdlib.h>
#include <string.h>

eid_status_t eid_lineage_log_init(eid_lineage_log_t* log, uint32_t capacity_pow2) {
    if (!log || capacity_pow2 == 0U || (capacity_pow2 & (capacity_pow2 - 1U)) != 0U) {
        return EID_ERR_INVALID_ARG;
    }
    memset(log, 0, sizeof(*log));
    log->entries = (eid_lineage_entry_t*)calloc(capacity_pow2, sizeof(eid_lineage_entry_t));
    if (!log->entries) return EID_ERR_OUT_OF_MEMORY;
    log->capacity = capacity_pow2;
    log->mask = capacity_pow2 - 1U;
    return EID_OK;
}

void eid_lineage_log_destroy(eid_lineage_log_t* log) {
    if (!log) return;
    free(log->entries);
    memset(log, 0, sizeof(*log));
}

void eid_lineage_log_reset(eid_lineage_log_t* log) {
    if (!log || !log->entries) return;
    memset(log->entries, 0, log->capacity * sizeof(eid_lineage_entry_t));
    log->total_recorded = 0ULL;
}

void eid_lineage_record_birth(
    eid_lineage_log_t* log,
    uint64_t id,
    uint64_t parent_a_id,
    uint64_t parent_b_id,
    uint32_t species_id,
    uint32_t generation,
    uint64_t birth_tick,
    const eid_genome_t* genome
) {
    if (!log || !log->entries || id == 0ULL) return;
    eid_lineage_entry_t* e = &log->entries[(uint32_t)id & log->mask];
    e->id = id;
    e->parent_a_id = parent_a_id;
    e->parent_b_id = parent_b_id;
    e->species_id = species_id;
    e->generation = generation;
    e->birth_tick = birth_tick;
    e->death_tick = 0ULL;
    e->death_cause = (uint8_t)EID_DEATH_ALIVE;
    if (genome) {
        e->food_pref = genome->genes[EID_GENE_FOOD_PREFERENCE];
        e->armor = genome->genes[EID_GENE_ARMOR];
        e->body_size = genome->genes[EID_GENE_BODY_SIZE];
        e->max_speed = genome->genes[EID_GENE_MAX_SPEED];
        e->lifespan_gene = genome->genes[EID_GENE_LIFESPAN];
        e->optimal_temp = genome->genes[EID_GENE_OPTIMAL_TEMP];
        e->aquatic = genome->genes[EID_GENE_AQUATIC];
    }
    log->total_recorded += 1ULL;
}

void eid_lineage_record_death(
    eid_lineage_log_t* log,
    uint64_t id,
    uint64_t death_tick,
    eid_death_cause_t cause
) {
    if (!log || !log->entries || id == 0ULL) return;
    eid_lineage_entry_t* e = &log->entries[(uint32_t)id & log->mask];
    if (e->id == id) {
        e->death_tick = death_tick;
        e->death_cause = (uint8_t)cause;
    }
}

const eid_lineage_entry_t* eid_lineage_find(const eid_lineage_log_t* log, uint64_t id) {
    if (!log || !log->entries || id == 0ULL) return NULL;
    const eid_lineage_entry_t* e = &log->entries[(uint32_t)id & log->mask];
    return (e->id == id) ? e : NULL;
}

uint32_t eid_lineage_find_children(
    const eid_lineage_log_t* log,
    uint64_t parent_id,
    const eid_lineage_entry_t** out_children,
    uint32_t max_out
) {
    if (!log || !log->entries || parent_id == 0ULL || !out_children || max_out == 0U) {
        return 0U;
    }
    uint32_t found = 0U;
    uint32_t scan = (log->capacity < 8192U) ? log->capacity : 8192U;
    for (uint32_t offset = 1U; offset < scan && found < max_out; ++offset) {
        const eid_lineage_entry_t* e = &log->entries[(uint32_t)(parent_id + offset) & log->mask];
        if (e->id > parent_id && (e->parent_a_id == parent_id || e->parent_b_id == parent_id)) {
            out_children[found++] = e;
        }
    }
    return found;
}

const char* eid_death_cause_str(uint8_t cause) {
    switch (cause) {
        case EID_DEATH_ALIVE: return "Alive";
        case EID_DEATH_STARVATION: return "Starvation";
        case EID_DEATH_AGE: return "Old Age";
        case EID_DEATH_PREDATION: return "Predation";
        case EID_DEATH_TOXICITY: return "Toxicity";
        case EID_DEATH_DISEASE: return "Disease";
        default: return "Unknown";
    }
}
