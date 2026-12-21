#ifndef EIDOLON_PERSISTENCE_CHECKPOINT_H
#define EIDOLON_PERSISTENCE_CHECKPOINT_H

#include "eidolon/core/simulation.h"
#include "eidolon/core/types.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define EIDOLON_CHECKPOINT_MAGIC 0x31444945U /* "EID1" */
#define EIDOLON_CHECKPOINT_VERSION 1U

/**
 * Saves the complete deterministic simulation state to a versioned binary checkpoint.
 */
eid_status_t eid_checkpoint_save(const eid_simulation_t* sim, const char* path);

/**
 * Loads a binary checkpoint into a newly initialized simulation struct.
 * Supports resuming or branching by mutating sim->config afterwards.
 */
eid_status_t eid_checkpoint_load(eid_simulation_t* sim, const char* path);

/**
 * Exports a portable SQL transaction script (compatible with PostgreSQL & SQLite)
 * containing the simulation run metadata, species records, and summary snapshot.
 */
eid_status_t eid_export_sql_snapshot(const eid_simulation_t* sim, const char* experiment_name,
                                     const char* path);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_PERSISTENCE_CHECKPOINT_H */
