#ifndef EIDOLON_PERSISTENCE_SQLITE_STORE_H
#define EIDOLON_PERSISTENCE_SQLITE_STORE_H

#include "eidolon/core/simulation.h"
#include "eidolon/core/types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct eid_sqlite_store eid_sqlite_store_t;

bool eid_sqlite_is_supported(void);

eid_status_t eid_sqlite_store_open(eid_sqlite_store_t** out_store, const char* db_path,
                                   const char* experiment_name);

eid_status_t eid_sqlite_store_record_snapshot(eid_sqlite_store_t* store,
                                              const eid_simulation_t* sim);

void eid_sqlite_store_close(eid_sqlite_store_t* store);

#ifdef __cplusplus
}
#endif

#endif /* EIDOLON_PERSISTENCE_SQLITE_STORE_H */
