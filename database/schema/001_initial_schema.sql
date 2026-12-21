-- Eidolon PostgreSQL Research Database Schema (Migration 001)

CREATE TABLE IF NOT EXISTS experiment (
    experiment_id       BIGSERIAL PRIMARY KEY,
    name                TEXT NOT NULL,
    hypothesis          TEXT,
    created_at          TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS simulation_run (
    run_id              BIGSERIAL PRIMARY KEY,
    experiment_id       BIGINT NOT NULL REFERENCES experiment(experiment_id) ON DELETE CASCADE,
    seed                BIGINT NOT NULL,
    world_width         DOUBLE PRECISION NOT NULL CHECK (world_width > 0),
    world_height        DOUBLE PRECISION NOT NULL CHECK (world_height > 0),
    boundary_mode       TEXT NOT NULL CHECK (boundary_mode IN ('toroidal', 'reflective', 'bounded')),
    initial_population  INTEGER NOT NULL CHECK (initial_population >= 0),
    max_population      INTEGER NOT NULL CHECK (max_population > 0),
    mutation_enabled    BOOLEAN NOT NULL DEFAULT TRUE,
    recycling_enabled   BOOLEAN NOT NULL DEFAULT TRUE,
    started_at          TIMESTAMPTZ NOT NULL DEFAULT NOW(),
    finished_at         TIMESTAMPTZ
);

CREATE TABLE IF NOT EXISTS species (
    species_pk          BIGSERIAL PRIMARY KEY,
    run_id              BIGINT NOT NULL REFERENCES simulation_run(run_id) ON DELETE CASCADE,
    species_id          INTEGER NOT NULL,
    parent_species_id   INTEGER,
    origin_tick         BIGINT NOT NULL CHECK (origin_tick >= 0),
    extinct_tick        BIGINT,
    peak_population     INTEGER NOT NULL DEFAULT 0,
    UNIQUE (run_id, species_id)
);

CREATE TABLE IF NOT EXISTS organism (
    organism_pk         BIGSERIAL PRIMARY KEY,
    run_id              BIGINT NOT NULL REFERENCES simulation_run(run_id) ON DELETE CASCADE,
    organism_id         BIGINT NOT NULL,
    parent_id           BIGINT,
    species_id          INTEGER NOT NULL,
    generation          INTEGER NOT NULL CHECK (generation >= 0),
    birth_tick          BIGINT NOT NULL,
    death_tick          BIGINT,
    death_cause         TEXT CHECK (death_cause IN ('starvation', 'age', 'predation', 'toxicity', 'alive')),
    lifetime_food       DOUBLE PRECISION NOT NULL DEFAULT 0,
    offspring_count     INTEGER NOT NULL DEFAULT 0,
    UNIQUE (run_id, organism_id)
);

CREATE TABLE IF NOT EXISTS genome_trait (
    organism_pk         BIGINT NOT NULL REFERENCES organism(organism_pk) ON DELETE CASCADE,
    gene_name           TEXT NOT NULL,
    gene_value          DOUBLE PRECISION NOT NULL,
    PRIMARY KEY (organism_pk, gene_name)
);

CREATE TABLE IF NOT EXISTS population_snapshot (
    snapshot_id         BIGSERIAL PRIMARY KEY,
    run_id              BIGINT REFERENCES simulation_run(run_id) ON DELETE CASCADE,
    experiment_name     TEXT NOT NULL,
    seed                BIGINT NOT NULL,
    tick                BIGINT NOT NULL CHECK (tick >= 0),
    population          INTEGER NOT NULL CHECK (population >= 0),
    total_births        BIGINT NOT NULL CHECK (total_births >= 0),
    total_deaths        BIGINT NOT NULL CHECK (total_deaths >= 0),
    total_mutations     BIGINT NOT NULL CHECK (total_mutations >= 0),
    total_energy        DOUBLE PRECISION NOT NULL,
    total_nutrients     DOUBLE PRECISION NOT NULL,
    mean_generation     DOUBLE PRECISION NOT NULL,
    genetic_variance    DOUBLE PRECISION NOT NULL,
    state_hash          TEXT NOT NULL,
    recorded_at         TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS environmental_event (
    event_id            BIGSERIAL PRIMARY KEY,
    run_id              BIGINT NOT NULL REFERENCES simulation_run(run_id) ON DELETE CASCADE,
    tick                BIGINT NOT NULL,
    event_type          TEXT NOT NULL,
    magnitude           DOUBLE PRECISION NOT NULL,
    description         TEXT
);

CREATE INDEX IF NOT EXISTS idx_snapshot_run_tick ON population_snapshot(run_id, tick);
CREATE INDEX IF NOT EXISTS idx_organism_parent ON organism(run_id, parent_id);
CREATE INDEX IF NOT EXISTS idx_organism_species ON organism(run_id, species_id);
CREATE INDEX IF NOT EXISTS idx_species_origin ON species(run_id, origin_tick);
