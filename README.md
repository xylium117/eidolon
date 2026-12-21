<div align="center">

# EIDOLON

**An Experimental Computational Biology, Artificial Life, and Real-Time Evolutionary Ecosystem Platform**

[![Eidolon CI](https://github.com/xylium117/eidolon/actions/workflows/ci.yml/badge.svg)](https://github.com/xylium117/eidolon/actions/workflows/ci.yml)
[![CodeQL](https://github.com/xylium117/eidolon/actions/workflows/codeql.yml/badge.svg)](https://github.com/xylium117/eidolon/actions/workflows/codeql.yml)
[![C17](https://img.shields.io/badge/C-17%20Portable-blue.svg)](CMakeLists.txt)
[![OpenGL 4.5](https://img.shields.io/badge/OpenGL-4.5%20Core-5586a4.svg)](src/ui/gui_app.cpp)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

[Architecture](./docs/architecture.md) &bull; [Mathematical Models](./docs/mathematical-models.md) &bull; [Changelog](./CHANGELOG.md) &bull; [Security](./.github/SECURITY.md)

</div>

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Core Engineering Philosophy](#2-core-engineering-philosophy)
3. [Core Capabilities](#3-core-capabilities)
4. [Mathematical Foundations](#4-mathematical-foundations)
5. [System Architecture](#5-system-architecture)
6. [Technology Stack](#6-technology-stack)
7. [Installation](#7-installation)
8. [Quick Start](#8-quick-start)
9. [Usage Examples](#9-usage-examples)
10. [Performance & Numerical Reliability](#10-performance--numerical-reliability)
11. [Testing & Validation](#11-testing--validation)
12. [Documentation](#12-documentation)
13. [Roadmap](#13-roadmap)
14. [Contributing](#14-contributing)
15. [License](#15-license)
16. [References](#16-references)

---

## 1. Introduction

**Eidolon** is an open-source, high-performance artificial life and evolutionary ecosystem simulation platform combining a **pure C17 simulation kernel** (`eidolon_core`), an **OpenGL 4.5 + GLSL** procedural rendering pipeline, a **Dear ImGui** scientific research workstation, **SQLite3 / PostgreSQL** relational analytics, and a **singular unified executable** (`eidolon.exe` / `eidolon`).

Rather than scripting evolutionary milestones or imposing centralized fitness functions, Eidolon models autonomous organisms competing in continuous 2D space under coupled energetic, ecological, sensory, and environmental constraints. Natural selection, predator-prey limit cycles, mutualistic/parasitic coevolution, speciation, and niche partitioning emerge directly from local interactions, heritable diploid genetics, and finite resource thermodynamics.

---

## 2. Core Engineering Philosophy

Every subsystem in Eidolon adheres to six core engineering invariants:

- **Pure C17 Simulation Kernel**: All world physics, spatial partitioning, genetics, neural inference, ecology, and checkpoint serialization are written in portable C17 (`eidolon_core`) with zero per-tick heap allocations and zero coupling to rendering or database latency.
- **Data-Oriented Memory Architecture**: Organisms are stored in Structure-of-Arrays (SoA) buffers backed by generational entity handles (`eid_handle_t`) to prevent stale references and maximize AVX2 cache locality.
- **Deterministic Reproducibility**: Independent **PCG32** PRNG streams (`world`, `init`, `mutation`, `reproduction`, `events`, `behaviour`) and sequential reduction orderings guarantee bit-identical state hashes (`eid_simulation_state_hash`) across 1-thread and multi-thread runs.
- **Thermodynamic & Numerical Stability**: Environmental fields enforce explicit CFL stability bounds (`0 <= lambda <= 1/4` via automatic substepping), non-negative resource clamping, and strict energy conservation across predation, symbiosis, and parasitism.
- **Emergent Selection Without Oracle Fitness**: Reproductive success arises solely from foraging, metabolic efficiency, thermal/toxic tolerance, predator evasion, and survival; composite fitness metrics are computed strictly for observation.
- **Unified Single-Binary Delivery**: The interactive GPU workstation, headless CLI runner, multi-seed batch sweep engine, and built-in benchmark suite compile into one standalone binary.

---

## 3. Core Capabilities

### World Environment & Biogeochemistry
- **Continuous 2D Multi-Field World**: Supports `toroidal`, `reflective`, and `bounded` domains with spatial **Nutrients** (grass), **Woody Shrubs**, **Seasonal Fruits**, **Aquatic Phytoplankton**, **Carrion**, **Soil Microbes**, **Temperature**, **Toxicity**, **Pheromones**, **Alarm Signals**, **Elevation**, **Moisture**, and **Downhill River Currents** (`flow_x`, `flow_y`).
- **Climate, Weather & Geological Epochs**: Coupled diurnal sunlight, seasonal temperature/rainfall oscillations, moving rainstorm fronts, atmospheric **O₂ / CO₂** coupling, long-term glacial/interglacial **sea-level shifts**, and periodic **volcanic** ash/CO₂ pulses.

### Organism Physiology, Genetics & Neuroevolution
- **33-Gene Diploid Genome**: Homologous allele pairs with dominance/additive expression covering kinematics, body size, armor, venom, camouflage, aquatic adaptation, parental care, multi-segment morphology (`segments`, `fin_size`), sensory cone (`fov_angle`), and circadian `activity_phase`.
- **NEAT-Style Topology Evolution**: Recurrent neural controller (`8 + 6 -> 6 -> 4`, 108 candidate synapses) with structural add/prune mutations, mask crossover, and per-synapse ATP metabolic upkeep (`0.0025 * active_synapses`).
- **4-Stage Lifecycle & Plasticity**: `Embryo -> Juvenile -> Adult -> Elder` ontogeny, gut digestion queue, circadian sleep & cold torpor (`sleep_state`), thermal acclimatization, *Daphnia*-style inducible armor, and spatial food/danger memory with vertical/horizontal cultural transmission.

### Ecology, Speciation & Analytics
- **Multi-Guild Food Web**: Coexisting Herbivores, Carnivore Predators (Holling Type III sigmoid response + Beddington-DeAngelis interference), Scavengers, Mutualistic Symbionts (pollinators/cleaners), Macro-Parasites, Aquatic Swimmers, and Red Queen genotype-specific pathogens.
- **Lineage & Speciation**: Incremental genetic-distance speciation, `O(children)` 262,144-entry ring-buffer lineage graph, Shannon species entropy, and emergence event detection.

### Real-Time GPU Workstation & Persistence
- **Zero-Stall OpenGL 4.5 + GLSL Pipeline**: Triple-buffered persistent coherent mapped VBO (`glBufferStorage` + `GLsync` fences), procedural multi-segment SDF organism shaders, 9 `GL_R32F` environmental field textures, HDR bloom, and an adaptive `10.5 ms` 60 FPS frame budget.
- **Research UI & Persistence**: Organism Inspector, Deep Family Tree (5 ancestor / 4 descendant generations), Recursive Cladogram, 2D Trait-Space Radiation Plot, Lotka-Volterra Phase Portrait, live **SQLite3** streaming, PostgreSQL/SQLite schemas, and versioned `EID11` binary checkpoints.

---

## 4. Mathematical Foundations

### Environmental Diffusion & Numerical Stability

Nutrient, toxicity, pheromone, and plankton fields evolve via the 2D reaction-diffusion equation discretized on a five-point stencil:

$$u_{i,j}^{t+1} = u_{i,j}^{t} + \lambda \left(u_{i+1,j}^{t} + u_{i-1,j}^{t} + u_{i,j+1}^{t} + u_{i,j-1}^{t} - 4u_{i,j}^{t}\right), \qquad \lambda = \frac{D\,\Delta t}{\Delta x^2}$$

To prevent numerical oscillation or negative concentrations, `eid_world_diffuse_nutrients` automatically partitions `dt` into `substeps` whenever raw `lambda > 0.20`, strictly satisfying the explicit 2D stability bound `0 <= lambda <= 1/4`.

### Kleiber Metabolic Scaling & Energy Budget

Basal metabolism scales with structural mass `M` (including armor penalty) via Kleiber's `3/4` power law, while locomotion scales super-linearly with velocity:

$$E_{t+\Delta t} = E_t + E_{\text{gut}} - \left(B_{\text{basal}}(M) + k_m M^\alpha \|v\|^\beta + k_s R_{\text{sense}}\right)\Delta t$$

Circadian sleep (`0.45x`) and cold torpor (`0.28x`) discount basal expenditure, while active neural synapses and venom incur explicit ATP upkeep.

### Holling Type III Predation & Genetic Distance

Predation capture probability incorporates a Holling Type III sigmoid functional response over prey density (`ref_k = 240`), preventing predator over-exploitation at low prey density and producing closed-cycle Lotka-Volterra oscillations. Genetic similarity between genomes `g` and `h` is measured via weighted normalized Euclidean distance:

$$d(g, h) = \sqrt{\frac{\sum_{i=1}^{n} w_i (g_i - h_i)^2}{\sum_{i=1}^{n} w_i}}, \qquad H = -\sum_{k=1}^{S} p_k \ln p_k$$

where `H` tracks Shannon species diversity across active clades.

---

## 5. System Architecture

```mermaid
flowchart TD
    CFG["Experiment JSON / CLI"] --> SIM["Simulation Controller\nFixed Timestep + PCG32"]

    subgraph CORE["Core C17 Engine (eidolon_core)"]
        WLD["World Fields\nFlora · Currents · Storms · Epochs"]
        ORG["SoA Organism Store\nGenerational Handles · Memory"]
        GEN["Diploid Genetics\n33 Genes · NEAT · Speciation"]
        ECO["Ecology & Spatial Grid\nHolling III · Symbiosis · Pathogens"]
        ANA["Analytics & Lineage\nShannon H · O(children) Graph"]
    end

    SIM --> CORE
    CORE --> SNAP["Render Snapshot\nTriple-Buffered Persistent VBO"]
    CORE --> DB["SQLite3 / PostgreSQL\n& EID11 Checkpoints"]
    SNAP --> GL["OpenGL 4.5 + GLSL\nMulti-Segment SDF · Bloom"]
    GL --> UI["Dear ImGui Workstation\nInspector · Cladogram · Phase Plot"]
```

---

## 6. Technology Stack

| Layer | Implementation |
| :--- | :--- |
| **Core Simulation Kernel** | Portable C17 (`eidolon_core`), AVX2 SIMD (`/O2 /Oi /Ot /arch:AVX2` / `-O3`) |
| **Concurrency** | Native C17 Worker Pool (`Win32` Critical Section / `pthreads`) |
| **Graphics & Shaders** | OpenGL 4.5 Core Profile, GLSL 450, GLAD, GLFW 3 |
| **Research Workstation UI** | Dear ImGui (C++17 bridge in `src/ui/gui_app.cpp`) |
| **Persistence & Analytics** | SQLite3 (live streaming), PostgreSQL schemas, `EID11` binary checkpoints |
| **Build & CI/CD** | CMake 3.16+, vcpkg, CTest (9 suites), GitHub Actions, CodeQL |

---

## 7. Installation

### Prerequisites

- **C17 / C++17 Compiler**: MSVC 2022 (`19.44+`), GCC (`11+`), or Clang (`14+`).
- **CMake**: `3.16+`.
- **Optional (GUI + Live SQLite)**: `vcpkg` with `glfw3`, `glad`, `imgui[glfw-binding,opengl3-binding]`, and `unofficial-sqlite3`.

### Build Single Unified Executable (Windows + vcpkg GUI)

```powershell
git clone https://github.com/xylium117/eidolon.git
cd eidolon
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DEIDOLON_BUILD_TESTS=OFF
cmake --build build --config Release
```

This produces **one singular executable**: `build/Release/eidolon.exe`.

### Build Headless / Portable (Linux / macOS)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DEIDOLON_ENABLE_GUI=OFF -DEIDOLON_ENABLE_SQLITE=OFF
cmake --build build --parallel
```

---

## 8. Quick Start

```powershell
# Launch the interactive OpenGL 4.5 + Dear ImGui Research Workstation
.\build\Release\eidolon.exe
```

Or run a deterministic 20,000-tick headless ecosystem experiment:

```powershell
.\build\Release\eidolon.exe run --headless --seed 42 --ticks 20000 --report-every 4000 --threads 4
```

---

## 9. Usage Examples

```powershell
# Run from a JSON experiment configuration with live SQLite and CSV output
.\build\Release\eidolon.exe run --config experiments\default.json --ticks 5000 --sqlite run.db --csv run.csv

# Run a multi-seed batch parameter sweep
.\build\Release\eidolon.exe sweep --seeds 5 --ticks 1000 --csv sweep.csv

# Save and resume from a versioned EID11 checkpoint
.\build\Release\eidolon.exe run --seed 42 --ticks 2000 --save-checkpoint world_2k.eid
.\build\Release\eidolon.exe run --load-checkpoint world_2k.eid --ticks 4000

# Run the built-in performance benchmark
.\build\Release\eidolon.exe benchmark --threads 1
```

---

## 10. Performance & Numerical Reliability

### Built-in Benchmark (`v2.3.1`, MSVC 19.44 Release `/O2 /arch:AVX2`, `eidolon.exe benchmark`)

| Initial Pop | Final Pop | Ticks | Avg Tick | P95 Tick | Throughput |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 200 | 636 | 150 | 3.000 ms | 8.000 ms | **333.3 ticks/s** |
| 1,000 | 2,230 | 150 | 6.140 ms | 13.000 ms | **162.9 ticks/s** |
| 4,000 | 5,744 | 80 | 16.350 ms | 26.000 ms | **61.2 ticks/s** |

### 20,000-Tick Ecological Coexistence Verification (`seed=42`, `threads=4`)

- **Tick 4,000**: `pop=941 (H:119 P:611 S:209 Sym:2)` | `sp=5` | `gen=11.07`
- **Tick 8,000**: `pop=1,249 (H:1,096 P:79 S:74)` | `sp=5` | `gen=28.15`
- **Tick 12,000**: `pop=680 (H:303 P:39 S:338)` | `sp=4` | `gen=41.38`
- **Tick 20,000**: `pop=1,686 (H:1,634 P:30 S:22)` | `sp=3` | `gen=59.41`

---

## 11. Testing & Validation

Eidolon ships with **9 automated CTest suites** covering PRNG streams, arena/pool memory, diploid genetics & NEAT topology, world diffusion & epochs, toroidal spatial queries, analytics, `EID11` checkpoint round-trips, AI/ecology, and 1-thread vs. N-thread bit-exact determinism:

```powershell
cmake -S . -B build_tests -DEIDOLON_BUILD_TESTS=ON -DEIDOLON_ENABLE_GUI=OFF -DEIDOLON_ENABLE_SQLITE=OFF
cmake --build build_tests --config Release
ctest --test-dir build_tests -C Release --output-on-failure
```

CI additionally runs **Clang Debug with AddressSanitizer + UndefinedBehaviorSanitizer** (`-fsanitize=address,undefined`) and validates SQLite schema integrity on every push.

---

## 12. Documentation

- [Architecture Overview](docs/architecture.md)
- [Mathematical Models](docs/mathematical-models.md)
- [Changelog](CHANGELOG.md)
- [Contributing Guide](CONTRIBUTING.md)
- [Security Policy](.github/SECURITY.md)

---

## 13. Roadmap

- [x] Core C17 SoA engine, PCG32 streams, toroidal spatial grid, and 9 CTest suites
- [x] OpenGL 4.5 + GLSL procedural SDF rendering, HDR bloom, and Dear ImGui workstation
- [x] 33-gene diploid genetics, NEAT synapse topology, 4-stage lifecycle, and phenotypic plasticity
- [x] Multi-species flora, circadian sleep/torpor, spatial/cultural memory, microbes, currents & geological epochs
- [x] AVX2 SIMD, parallel flora regeneration, and triple-buffered persistent GPU pipeline (`60 FPS`)
- [x] Optional GPU compute shader acceleration backend for 500k+ organism fields

---

## 14. Contributing

Contributions are welcome! Please read [CONTRIBUTING.md](CONTRIBUTING.md) and configure the repository commit template before committing:

```bash
git config commit.template .gitmessage
```

All commits follow Conventional Commits (`<type>(<scope>): <short imperative summary>`).

---

## 15. License

Licensed under the **MIT License** — Copyright (c) 2026 **Ayushman Sarkar**. See [LICENSE](LICENSE) for full details.

---

## 16. References

1. Lotka, A. J. (1925). *Elements of Physical Biology*. Williams & Wilkins.
2. Volterra, V. (1926). Fluctuations in the abundance of a species considered mathematically. *Nature*, 118, 558–560.
3. Kleiber, M. (1932). Body size and metabolism. *Hilgardia*, 6(11), 315–353.
4. Shannon, C. E. (1948). A mathematical theory of communication. *Bell System Technical Journal*, 27, 379–423.
5. Holling, C. S. (1959). The components of predation as revealed by a study of small-mammal predation of the European pine sawfly. *The Canadian Entomologist*, 91(5), 293–320.
6. Van Valen, L. (1973). A new evolutionary law. *Evolutionary Theory*, 1, 1–30.
7. Stanley, K. O., & Miikkulainen, R. (2002). Evolving neural networks through augmenting topologies. *Evolutionary Computation*, 10(2), 99–127.
