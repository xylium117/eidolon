-- Eidolon SQLite Portable Research Schema (Migration 001)

CREATE TABLE IF NOT EXISTS population_snapshot (
    snapshot_id         INTEGER PRIMARY KEY AUTOINCREMENT,
    experiment_name     TEXT NOT NULL,
    seed                INTEGER NOT NULL,
    tick                INTEGER NOT NULL CHECK (tick >= 0),
    population          INTEGER NOT NULL CHECK (population >= 0),
    total_births        INTEGER NOT NULL CHECK (total_births >= 0),
    total_deaths        INTEGER NOT NULL CHECK (total_deaths >= 0),
    total_mutations     INTEGER NOT NULL CHECK (total_mutations >= 0),
    total_energy        REAL NOT NULL,
    total_nutrients     REAL NOT NULL,
    mean_generation     REAL NOT NULL,
    genetic_variance    REAL NOT NULL,
    state_hash          TEXT NOT NULL
);

CREATE TABLE IF NOT EXISTS species (
    run_id              INTEGER NOT NULL,
    species_id          INTEGER NOT NULL,
    parent_species_id   INTEGER,
    origin_tick         INTEGER NOT NULL,
    extinct_tick        INTEGER,
    peak_population     INTEGER NOT NULL DEFAULT 0,
    PRIMARY KEY (run_id, species_id)
);

CREATE INDEX IF NOT EXISTS idx_sqlite_snapshot_tick ON population_snapshot(experiment_name, seed, tick);
