-- Eidolon Analytical SQL Queries (PostgreSQL)

-- 1. Longest-surviving species per simulation run
SELECT
    s.run_id,
    s.species_id,
    s.origin_tick,
    COALESCE(s.extinct_tick, max_t.last_tick) AS end_tick,
    COALESCE(s.extinct_tick, max_t.last_tick) - s.origin_tick AS duration_ticks,
    s.peak_population
FROM species s
JOIN (
    SELECT run_id, MAX(tick) AS last_tick
    FROM population_snapshot
    GROUP BY run_id
) max_t ON max_t.run_id = s.run_id
ORDER BY duration_ticks DESC
LIMIT 20;

-- 2. Recursive descendant count from a founder organism lineage
WITH RECURSIVE lineage AS (
    SELECT o.run_id, o.organism_id, o.parent_id, 0 AS depth
    FROM organism o
    WHERE o.parent_id = 0
    UNION ALL
    SELECT child.run_id, child.organism_id, child.parent_id, l.depth + 1
    FROM organism child
    JOIN lineage l ON child.run_id = l.run_id AND child.parent_id = l.organism_id
)
SELECT run_id, MAX(depth) AS max_lineage_depth, COUNT(*) AS total_descendants
FROM lineage
GROUP BY run_id;

-- 3. Trait correlation with reproductive success (offspring count)
SELECT
    o.run_id,
    gt.gene_name,
    CORR(gt.gene_value, o.offspring_count) AS pearson_r_offspring,
    AVG(gt.gene_value) AS mean_value,
    STDDEV_POP(gt.gene_value) AS stddev_value
FROM organism o
JOIN genome_trait gt ON gt.organism_pk = o.organism_pk
GROUP BY o.run_id, gt.gene_name
ORDER BY ABS(CORR(gt.gene_value, o.offspring_count)) DESC;

-- 4. Rolling population growth rate using window functions
SELECT
    run_id,
    tick,
    population,
    population - LAG(population) OVER (PARTITION BY run_id ORDER BY tick) AS pop_delta,
    AVG(population) OVER (
        PARTITION BY run_id ORDER BY tick ROWS BETWEEN 5 PRECEDING AND CURRENT ROW
    ) AS rolling_avg_pop
FROM population_snapshot
ORDER BY run_id, tick;
