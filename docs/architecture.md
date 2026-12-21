# Eidolon Phase 1 Architecture

The core simulation engine is strictly decoupled from rendering, UI, and database persistence. Every subsystem is implemented in portable C17 with explicit ownership and zero global mutable state.

## Module Layout

| Module | Header | Source | Responsibility |
| --- | --- | --- | --- |
| Core types | `include/eidolon/core/types.h` | `src/core/allocator.c` | Status codes, vectors, boundary/behaviour enums |
| PRNG | `include/eidolon/core/rng.h` | `src/core/rng.c` | Deterministic PCG32 with 6 independent streams |
| Memory | `include/eidolon/core/allocator.h` | `src/core/allocator.c` | Linear arena and aligned allocation tracking |
| Entities | `include/eidolon/core/entity.h` | `src/core/entity.c` | Generational handle pool with O(1) free list |
| Timestep | `include/eidolon/core/timestep.h` | `src/core/timestep.c` | Fixed-timestep accumulator and tick clock |
| Hashing | `include/eidolon/core/hash.h` | `src/core/hash.c` | FNV-1a 64-bit state hashing |
| Genetics | `include/eidolon/genetics/genome.h` | `src/genetics/genome.c` | 12-gene genome, Gaussian mutation, distance |
| World | `include/eidolon/world/world.h` | `src/world/world.c` | Continuous 2D space, nutrient/temp fields, diffusion |
| Organisms | `include/eidolon/organism/organism.h` | `src/organism/organism.c` | Structure-of-Arrays (SoA) storage & lifecycle |
| Simulation | `include/eidolon/core/simulation.h` | `src/core/simulation.c` | Phased deterministic update loop & statistics |
| CLI | — | `src/main.c` | Headless experiment runner and CSV exporter |

## Memory Representation

Organisms use a **Structure-of-Arrays (SoA)** layout rather than an Array-of-Structures (AoS). Each attribute (`pos_x`, `pos_y`, `energy`, `age`, etc.) lives in its own contiguous pre-allocated array indexed by `eid_handle_t.index`. This eliminates per-organism heap allocations during simulation ticks and improves CPU cache utilization during sequential phase passes.

Generational handles (`{index, generation}`) guarantee that recycled slots never alias stale references; releasing a slot increments its generation (skipping `0` so `eid_handle_invalid()` remains unique).

## Determinism

Each subsystem owns an independent PCG32 stream (`world`, `init`, `mutation`, `reproduction`, `events`, `behaviour`). Running identical configurations and seeds on the same build/platform produces identical 64-bit FNV-1a state hashes across ticks. Note that cross-compiler or cross-architecture floating-point rounding (`libm` differences) can cause divergence in long trajectories.
