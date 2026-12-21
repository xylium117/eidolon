#!/usr/bin/env python3
"""Offline analysis utility for Eidolon CSV exports.

Usage:
    python tools/analysis/analyze_run.py run_42.csv [--sqlite out.db]
"""

from __future__ import annotations

import argparse
import csv
import math
import sqlite3
from pathlib import Path


def mean(vals: list[float]) -> float:
    return sum(vals) / len(vals) if vals else 0.0


def stddev(vals: list[float]) -> float:
    if len(vals) < 2:
        return 0.0
    m = mean(vals)
    return math.sqrt(sum((v - m) ** 2 for v in vals) / (len(vals) - 1))


def main() -> None:
    parser = argparse.ArgumentParser(description="Analyze an Eidolon simulation CSV export.")
    parser.add_argument("csv_path", type=Path, help="Path to Eidolon CSV file")
    parser.add_argument("--sqlite", type=Path, default=None, help="Optional SQLite DB output path")
    parser.add_argument("--experiment", type=str, default="cli_analysis", help="Experiment name")
    parser.add_argument("--seed", type=int, default=0, help="Seed metadata for SQLite export")
    args = parser.parse_args()

    with args.csv_path.open("r", encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))

    if not rows:
        print("CSV file is empty.")
        return

    pops = [int(r["population"]) for r in rows]
    gens = [float(r["mean_generation"]) for r in rows]
    vars_ = [float(r["genetic_variance"]) for r in rows]
    effs = [float(r["mean_efficiency"]) for r in rows]

    print(f"Eidolon Run Analysis: {args.csv_path}")
    print(f"  Snapshots:          {len(rows)}")
    print(f"  Tick range:         {rows[0]['tick']} -> {rows[-1]['tick']}")
    print(f"  Population min/max: {min(pops)} / {max(pops)} (mean {mean([float(p) for p in pops]):.1f}, sd {stddev([float(p) for p in pops]):.1f})")
    print(f"  Generation start->: {gens[0]:.2f} -> {gens[-1]:.2f}")
    print(f"  Efficiency start->: {effs[0]:.4f} -> {effs[-1]:.4f}")
    print(f"  Variance start->:   {vars_[0]:.6f} -> {vars_[-1]:.6f}")
    print(f"  Final state hash:   {rows[-1]['state_hash']}")

    if args.sqlite is not None:
        schema_path = Path(__file__).resolve().parents[2] / "database" / "schema" / "001_sqlite_schema.sql"
        conn = sqlite3.connect(args.sqlite)
        conn.executescript(schema_path.read_text(encoding="utf-8"))
        conn.executemany(
            """
            INSERT INTO population_snapshot
            (experiment_name, seed, tick, population, total_births, total_deaths,
             total_mutations, total_energy, total_nutrients, mean_generation,
             genetic_variance, state_hash)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
            """,
            [
                (
                    args.experiment,
                    args.seed,
                    int(r["tick"]),
                    int(r["population"]),
                    int(r["total_births"]),
                    int(r["total_deaths"]),
                    int(r["total_mutations"]),
                    float(r["total_energy"]),
                    float(r["total_nutrients"]),
                    float(r["mean_generation"]),
                    float(r["genetic_variance"]),
                    r["state_hash"],
                )
                for r in rows
            ],
        )
        conn.commit()
        conn.close()
        print(f"  Loaded {len(rows)} snapshots into SQLite: {args.sqlite}")


if __name__ == "__main__":
    main()
