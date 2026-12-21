# Eidolon — Artificial Life and Evolutionary Ecosystem Simulator

Eidolon is an open-source, high-performance artificial life and evolutionary ecosystem simulation platform written in **C17**. It models autonomous organisms that sense local nutrient gradients, move through continuous 2D space, compete for resources, metabolize energy under physiological trade-offs, reproduce with heritable mutation, die naturally, and recycle biomass back into the environment.

## Current Status — v0.2.0 (Phases 1–5 & Core Phase 7)

![Eidolon CI](https://github.com/xylium117/eidolon/actions/workflows/ci.yml/badge.svg)

Eidolon delivers a self-contained, deterministic, headless C17 simulation engine with zero external runtime dependencies beyond the C standard library and math library:

- **Core Foundation**: Fixed-width status/types, PCG32 deterministic PRNG with 6 independent subsystem streams, aligned arena allocator, generational entity handle pool, fixed-timestep accumulator, and FNV-1a 64-bit state hashing.
- **Continuous 2D World**: Toroidal (default), reflective, and bounded boundary modes; spatially distributed nutrient and temperature fields; Gaussian resource clusters; explicit 2D 5-point diffusion with automatic substepping (`0 <= lambda <= 0.25`); bounded logistic regeneration; guaranteed non-negative consumption.
- **Evolvable Genetics**: 12 heritable genes with valid ranges, default values, and similarity weights; deterministic Gaussian mutation with optional rare large-scale mutation events; normalized weighted Euclidean genetic distance.
- **Structure-of-Arrays (SoA) Organisms**: Contiguous, cache-friendly storage with zero per-organism heap allocations and generational handle validation.
- **Phased Fixed-Timestep Engine**:
  1. Nutrient diffusion & regeneration
  2. Local gradient sensing, foraging/wandering behaviour & semi-implicit Euler movement
  3. Capped resource acquisition & metabolic energy accounting
  4. Snapshot-based asexual reproduction & mutation
  5. Starvation/age mortality & nutrient recycling
  6. Population/trait statistics collection & state hashing
- **Headless CLI**: Configurable runs with periodic stdout reporting and CSV export.
- **Automated Test Suite**: CTest-integrated unit, numerical, deterministic, and ecological tests.

## Building

Requires **CMake 3.16+** and a **C17** compiler (MSVC, GCC, or Clang).

```powershell
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

On Linux / macOS:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

## Quick Start

```powershell
.\build\Release\eidolon.exe run --seed 42 --ticks 1000 --init-pop 120 --report-every 100 --csv run_42.csv
```

Options: `--seed`, `--ticks`, `--init-pop`, `--max-pop`, `--width`, `--height`, `--report-every`, `--no-mutation`, `--no-recycling`, `--csv <path>`, `--headless`, `--help`.

## Documentation

- [Architecture](docs/architecture.md)
- [Mathematical Models](docs/mathematical-models.md)

## Roadmap

- Phase 1: Core simulation foundation (C17, headless, SoA, tests) — **Implemented**
- Phase 2: Real-time OpenGL 4.5+ / GLSL shader visualization & GLFW windowing
- Phase 3: Expanded genomes, speciation & evolutionary analytics
- Phase 4: Predator-prey dynamics, chemical signalling, biomes & disturbances
- Phase 5: PostgreSQL / SQLite research persistence & recursive lineage SQL queries
- Phase 6: Dear ImGui research laboratory interface & phylogenetic tree viewer
- Phase 7: Spatial partitioning, worker pool & benchmark suite
- Phase 8: Utility AI & evolvable neural behavioural networks
- Phase 9: Batch experiments, parameter sweeps, checkpoints & branching replay
- Phase 10: Cross-platform release engineering & CI/CD

## License

MIT (see repository root when added in release packaging).
