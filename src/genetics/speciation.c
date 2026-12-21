#include "eidolon/genetics/speciation.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

eid_status_t eid_species_registry_init(eid_species_registry_t* reg, uint32_t max_species,
                                       float distance_threshold) {
    if (!reg || max_species == 0U || distance_threshold <= 0.0f) {
        return EID_ERR_INVALID_ARG;
    }
    memset(reg, 0, sizeof(*reg));
    reg->records = (eid_species_record_t*)calloc(max_species, sizeof(eid_species_record_t));
    if (!reg->records)
        return EID_ERR_OUT_OF_MEMORY;
    reg->capacity = max_species;
    reg->next_species_id = 1U;
    reg->distance_threshold = distance_threshold;
    return EID_OK;
}

void eid_species_registry_destroy(eid_species_registry_t* reg) {
    if (!reg)
        return;
    free(reg->records);
    memset(reg, 0, sizeof(*reg));
}

void eid_species_registry_reset(eid_species_registry_t* reg) {
    if (!reg || !reg->records)
        return;
    memset(reg->records, 0, reg->capacity * sizeof(eid_species_record_t));
    reg->count = 0U;
    reg->active_count = 0U;
    reg->next_species_id = 1U;
}

uint32_t eid_species_classify(eid_species_registry_t* reg, const eid_genome_t* genome,
                              uint32_t parent_species_id, uint64_t tick) {
    if (!reg || !genome)
        return 1U;

    const eid_species_record_t* parent_rec = NULL;
    if (parent_species_id > 0U && parent_species_id <= reg->count) {
        parent_rec = &reg->records[parent_species_id - 1U];
        if (!parent_rec->extinct &&
            eid_genome_distance(genome, &parent_rec->representative) <= reg->distance_threshold) {
            return parent_rec->species_id;
        }
    }

    float best_d = reg->distance_threshold;
    uint32_t best_id = 0U;
    for (uint32_t i = 0; i < reg->count; ++i) {
        if (reg->records[i].extinct)
            continue;
        float d = eid_genome_distance(genome, &reg->records[i].representative);
        if (d <= best_d) {
            best_d = d;
            best_id = reg->records[i].species_id;
        }
    }
    if (best_id != 0U)
        return best_id;

    if (reg->count >= reg->capacity) {
        return (parent_species_id > 0U) ? parent_species_id : 1U;
    }

    eid_species_record_t* rec = &reg->records[reg->count++];
    rec->species_id = reg->next_species_id++;
    rec->parent_species_id = parent_species_id;
    rec->origin_tick = tick;
    rec->extinct_tick = 0ULL;
    rec->member_count = 0U;
    rec->peak_count = 0U;
    rec->extinct = false;
    rec->representative = *genome;
    rec->dominant_gene = EID_GENE_FOOD_PREFERENCE;
    rec->dominant_delta = 0.0f;
    rec->divergence_dist = 0.0f;

    if (parent_rec) {
        rec->divergence_dist = eid_genome_distance(genome, &parent_rec->representative);
        float max_nd = -1.0f;
        for (int g = 0; g < EID_GENE_COUNT; ++g) {
            float na = eid_genome_normalize_gene((eid_gene_id_t)g, genome->genes[g]);
            float nb =
                eid_genome_normalize_gene((eid_gene_id_t)g, parent_rec->representative.genes[g]);
            float nd = fabsf(na - nb);
            if (nd > max_nd) {
                max_nd = nd;
                rec->dominant_gene = (uint32_t)g;
                rec->dominant_delta = genome->genes[g] - parent_rec->representative.genes[g];
            }
        }
    }

    reg->active_count += 1U;
    return rec->species_id;
}

uint32_t eid_species_update_counts(eid_species_registry_t* reg, const eid_organism_store_t* store,
                                   uint64_t tick) {
    if (!reg || !store)
        return 0U;
    for (uint32_t i = 0; i < reg->count; ++i) {
        reg->records[i].member_count = 0U;
    }

    for (uint32_t i = 0; i < store->high_water; ++i) {
        if (!store->pool.alive[i])
            continue;
        uint32_t sid = store->species_id[i];
        if (sid > 0U && sid <= reg->count) {
            eid_species_record_t* rec = &reg->records[sid - 1U];
            rec->member_count += 1U;
            if (rec->member_count > rec->peak_count) {
                rec->peak_count = rec->member_count;
            }
        }
    }

    uint32_t active = 0U;
    for (uint32_t i = 0; i < reg->count; ++i) {
        eid_species_record_t* rec = &reg->records[i];
        if (rec->member_count > 0U) {
            rec->extinct = false;
            active += 1U;
        } else if (!rec->extinct && tick > rec->origin_tick) {
            rec->extinct = true;
            rec->extinct_tick = tick;
        }
    }
    reg->active_count = active;
    return active;
}
