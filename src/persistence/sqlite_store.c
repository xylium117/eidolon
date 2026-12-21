#include "eidolon/persistence/sqlite_store.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef EIDOLON_HAS_SQLITE
#include <sqlite3.h>

struct eid_sqlite_store {
    sqlite3* db;
    sqlite3_stmt* stmt_snap;
    sqlite3_stmt* stmt_species;
    char experiment_name[128];
    uint64_t run_id;
};

static const char* EID_SQLITE_DDL = "PRAGMA journal_mode=WAL;"
                                    "PRAGMA synchronous=NORMAL;"
                                    "CREATE TABLE IF NOT EXISTS population_snapshot ("
                                    "  snapshot_id      INTEGER PRIMARY KEY AUTOINCREMENT,"
                                    "  experiment_name  TEXT NOT NULL,"
                                    "  seed             INTEGER NOT NULL,"
                                    "  tick             INTEGER NOT NULL,"
                                    "  population       INTEGER NOT NULL,"
                                    "  total_births     INTEGER NOT NULL,"
                                    "  total_deaths     INTEGER NOT NULL,"
                                    "  total_mutations  INTEGER NOT NULL,"
                                    "  total_energy     REAL NOT NULL,"
                                    "  total_nutrients  REAL NOT NULL,"
                                    "  mean_generation  REAL NOT NULL,"
                                    "  genetic_variance REAL NOT NULL,"
                                    "  state_hash       TEXT NOT NULL"
                                    ");"
                                    "CREATE TABLE IF NOT EXISTS species ("
                                    "  run_id            INTEGER NOT NULL,"
                                    "  species_id        INTEGER NOT NULL,"
                                    "  parent_species_id INTEGER,"
                                    "  origin_tick       INTEGER NOT NULL,"
                                    "  extinct_tick      INTEGER,"
                                    "  peak_population   INTEGER NOT NULL DEFAULT 0,"
                                    "  PRIMARY KEY (run_id, species_id)"
                                    ");";

bool eid_sqlite_is_supported(void) { return true; }

eid_status_t eid_sqlite_store_open(eid_sqlite_store_t** out_store, const char* db_path,
                                   const char* experiment_name) {
    if (!out_store || !db_path)
        return EID_ERR_INVALID_ARG;
    *out_store = NULL;

    eid_sqlite_store_t* s = (eid_sqlite_store_t*)calloc(1, sizeof(*s));
    if (!s)
        return EID_ERR_OUT_OF_MEMORY;

    if (sqlite3_open(db_path, &s->db) != SQLITE_OK) {
        if (s->db)
            sqlite3_close(s->db);
        free(s);
        return EID_ERR_IO;
    }

    char* err = NULL;
    if (sqlite3_exec(s->db, EID_SQLITE_DDL, NULL, NULL, &err) != SQLITE_OK) {
        if (err)
            sqlite3_free(err);
        sqlite3_close(s->db);
        free(s);
        return EID_ERR_IO;
    }

    const char* snap_sql = "INSERT INTO population_snapshot "
                           "(experiment_name, seed, tick, population, total_births, total_deaths, "
                           "total_mutations, total_energy, total_nutrients, mean_generation, "
                           "genetic_variance, state_hash) "
                           "VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12);";

    const char* sp_sql =
        "INSERT OR REPLACE INTO species "
        "(run_id, species_id, parent_species_id, origin_tick, extinct_tick, peak_population) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6);";

    if (sqlite3_prepare_v2(s->db, snap_sql, -1, &s->stmt_snap, NULL) != SQLITE_OK ||
        sqlite3_prepare_v2(s->db, sp_sql, -1, &s->stmt_species, NULL) != SQLITE_OK) {
        eid_sqlite_store_close(s);
        return EID_ERR_IO;
    }

    snprintf(s->experiment_name, sizeof(s->experiment_name), "%s",
             experiment_name ? experiment_name : "eidolon_live");
    s->run_id = 1ULL;
    *out_store = s;
    return EID_OK;
}

eid_status_t eid_sqlite_store_record_snapshot(eid_sqlite_store_t* store,
                                              const eid_simulation_t* sim) {
    if (!store || !sim)
        return EID_ERR_INVALID_ARG;

    char hash_buf[32];
    snprintf(hash_buf, sizeof(hash_buf), "%016" PRIx64, sim->stats.state_hash);

    sqlite3_exec(store->db, "BEGIN TRANSACTION;", NULL, NULL, NULL);

    sqlite3_reset(store->stmt_snap);
    sqlite3_bind_text(store->stmt_snap, 1, store->experiment_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(store->stmt_snap, 2, (sqlite3_int64)sim->config.seed);
    sqlite3_bind_int64(store->stmt_snap, 3, (sqlite3_int64)sim->stats.tick);
    sqlite3_bind_int(store->stmt_snap, 4, (int)sim->stats.population);
    sqlite3_bind_int64(store->stmt_snap, 5, (sqlite3_int64)sim->stats.total_births);
    sqlite3_bind_int64(store->stmt_snap, 6, (sqlite3_int64)sim->stats.total_deaths);
    sqlite3_bind_int64(store->stmt_snap, 7, (sqlite3_int64)sim->stats.total_mutations);
    sqlite3_bind_double(store->stmt_snap, 8, sim->stats.total_organism_energy);
    sqlite3_bind_double(store->stmt_snap, 9, sim->stats.total_world_nutrients);
    sqlite3_bind_double(store->stmt_snap, 10, (double)sim->stats.mean_generation);
    sqlite3_bind_double(store->stmt_snap, 11, (double)sim->stats.genetic_variance);
    sqlite3_bind_text(store->stmt_snap, 12, hash_buf, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(store->stmt_snap);

    for (uint32_t i = 0; i < sim->species.count && rc == SQLITE_DONE; ++i) {
        const eid_species_record_t* r = &sim->species.records[i];
        sqlite3_reset(store->stmt_species);
        sqlite3_bind_int64(store->stmt_species, 1, (sqlite3_int64)sim->config.seed);
        sqlite3_bind_int(store->stmt_species, 2, (int)r->species_id);
        sqlite3_bind_int(store->stmt_species, 3, (int)r->parent_species_id);
        sqlite3_bind_int64(store->stmt_species, 4, (sqlite3_int64)r->origin_tick);
        if (r->extinct) {
            sqlite3_bind_int64(store->stmt_species, 5, (sqlite3_int64)r->extinct_tick);
        } else {
            sqlite3_bind_null(store->stmt_species, 5);
        }
        sqlite3_bind_int(store->stmt_species, 6, (int)r->peak_count);
        rc = sqlite3_step(store->stmt_species);
    }

    sqlite3_exec(store->db, "COMMIT;", NULL, NULL, NULL);
    return (rc == SQLITE_DONE) ? EID_OK : EID_ERR_IO;
}

void eid_sqlite_store_close(eid_sqlite_store_t* store) {
    if (!store)
        return;
    if (store->stmt_snap)
        sqlite3_finalize(store->stmt_snap);
    if (store->stmt_species)
        sqlite3_finalize(store->stmt_species);
    if (store->db)
        sqlite3_close(store->db);
    free(store);
}

#else

bool eid_sqlite_is_supported(void) { return false; }

eid_status_t eid_sqlite_store_open(eid_sqlite_store_t** out_store, const char* db_path,
                                   const char* experiment_name) {
    (void)out_store;
    (void)db_path;
    (void)experiment_name;
    return EID_ERR_IO;
}

eid_status_t eid_sqlite_store_record_snapshot(eid_sqlite_store_t* store,
                                              const eid_simulation_t* sim) {
    (void)store;
    (void)sim;
    return EID_ERR_IO;
}

void eid_sqlite_store_close(eid_sqlite_store_t* store) { (void)store; }

#endif
