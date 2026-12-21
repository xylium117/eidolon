#!/usr/bin/env python3
"""Publication-grade 300-DPI figure generator for Eidolon CSV & SQLite runs.

Usage:
    python tools/analysis/plot_figures.py run.csv [--sqlite run.db] [--out-dir figures]
"""

from __future__ import annotations

import argparse
import csv
import sqlite3
import sys
from pathlib import Path


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate publication-grade Eidolon figures.")
    parser.add_argument("csv_path", type=Path, help="Eidolon CSV export path")
    parser.add_argument("--sqlite", type=Path, default=None, help="Optional SQLite .db path for phylogeny plot")
    parser.add_argument("--out-dir", type=Path, default=Path("figures"), help="Output directory")
    args = parser.parse_args()

    try:
        import matplotlib.pyplot as plt
    except ImportError:
        print(
            "matplotlib is required for 300-DPI figure generation (pip install matplotlib).",
            file=sys.stderr,
        )
        return 1

    with args.csv_path.open("r", encoding="utf-8", newline="") as f:
        rows = list(csv.DictReader(f))

    if not rows:
        print("CSV file is empty.", file=sys.stderr)
        return 1

    args.out_dir.mkdir(parents=True, exist_ok=True)
    plt.style.use("dark_background")

    ticks = [int(r["tick"]) for r in rows]
    herbs = [int(r["herbivores"]) for r in rows]
    preds = [int(r["predators"]) for r in rows]
    scavs = [int(r["population"]) - int(r["herbivores"]) - int(r["predators"]) for r in rows]
    entropy = [float(r["species_entropy"]) for r in rows]
    eff = [float(r["mean_efficiency"]) for r in rows]
    speed = [float(r["mean_speed"]) for r in rows]
    size = [float(r["mean_body_size"]) for r in rows]

    # Figure 1: Trophic Dynamics
    fig, ax = plt.subplots(figsize=(9, 4.5), dpi=300)
    ax.plot(ticks, herbs, color="#37e1c3", lw=2.0, label="Herbivores")
    ax.plot(ticks, preds, color="#f54869", lw=2.0, label="Predators")
    ax.plot(ticks, scavs, color="#eea53a", lw=1.6, label="Scavengers")
    ax.set_title("Eidolon Trophic Guild Dynamics")
    ax.set_xlabel("Simulation Tick")
    ax.set_ylabel("Population")
    ax.grid(alpha=0.2)
    ax.legend()
    fig.tight_layout()
    fig.savefig(args.out_dir / "fig1_trophic_dynamics.png", dpi=300)
    plt.close(fig)

    # Figure 2: Lotka-Volterra Phase Portrait
    fig, ax = plt.subplots(figsize=(5.5, 5.0), dpi=300)
    sc = ax.scatter(herbs, preds, c=ticks, cmap="viridis", s=18, alpha=0.85)
    ax.plot(herbs, preds, color="#88d8d0", lw=0.8, alpha=0.4)
    ax.set_title("Herbivore–Predator Phase Portrait")
    ax.set_xlabel("Herbivore Population")
    ax.set_ylabel("Predator Population")
    ax.grid(alpha=0.2)
    fig.colorbar(sc, ax=ax, label="Tick")
    fig.tight_layout()
    fig.savefig(args.out_dir / "fig2_phase_portrait.png", dpi=300)
    plt.close(fig)

    # Figure 3: Trait Evolution & Shannon Entropy
    fig, axes = plt.subplots(2, 1, figsize=(9, 6), dpi=300, sharex=True)
    axes[0].plot(ticks, speed, color="#56b4e9", label="Mean Max Speed")
    axes[0].set_ylabel("Speed")
    axes[0].grid(alpha=0.2)
    ax_r = axes[0].twinx()
    ax_r.plot(ticks, size, color="#e69f00", ls="--", label="Mean Body Size")
    ax_r.set_ylabel("Body Size")
    axes[1].plot(ticks, entropy, color="#cc79a7", lw=2.0, label="Shannon Entropy H")
    axes[1].set_xlabel("Simulation Tick")
    axes[1].set_ylabel("Entropy H")
    axes[1].grid(alpha=0.2)
    axes[0].set_title("Trait Evolution & Community Diversity")
    fig.tight_layout()
    fig.savefig(args.out_dir / "fig3_trait_evolution.png", dpi=300)
    plt.close(fig)

    # Figure 4: Phylogenetic Clade Timeline (from SQLite if provided)
    if args.sqlite is not None and args.sqlite.exists():
        conn = sqlite3.connect(args.sqlite)
        sp_rows = conn.execute(
            "SELECT species_id, parent_species_id, origin_tick, extinct_tick, peak_population "
            "FROM species ORDER BY origin_tick ASC LIMIT 40"
        ).fetchall()
        conn.close()
        if sp_rows:
            max_t = max(ticks) if ticks else 1
            fig, ax = plt.subplots(figsize=(9, 5), dpi=300)
            for idx, (sid, _pid, t0, t1, peak) in enumerate(sp_rows):
                end_t = t1 if t1 is not None else max_t
                ax.plot([t0, end_t], [idx, idx], lw=max(1.5, min(6.0, peak * 0.04)), label=f"#{sid}")
                ax.scatter([t0], [idx], s=24)
            ax.set_title("Phylogenetic Species Lifespans")
            ax.set_xlabel("Simulation Tick")
            ax.set_ylabel("Species Index")
            ax.grid(alpha=0.2)
            fig.tight_layout()
            fig.savefig(args.out_dir / "fig4_species_phylogeny.png", dpi=300)
            plt.close(fig)

    print(f"Generated 300-DPI figures in {args.out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
