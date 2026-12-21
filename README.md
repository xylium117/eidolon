# Eidolon — Artificial Life and Evolutionary Ecosystem Simulator

![Eidolon CI](https://github.com/xylium117/eidolon/actions/workflows/ci.yml/badge.svg)

**Eidolon** is an open-source, high-performance artificial life and evolutionary ecosystem simulation platform with a **pure C17 core simulation engine**, real-time **OpenGL 4.5 + GLSL** procedural rendering, a **Dear ImGui** scientific research workstation, **live SQLite** persistence, and a **singular unified `eidolon` executable**.

## Capabilities (v1.0.0)

- **Core C17 Simulation Engine (`eidolon_core`)**:
  - Structure-of-Arrays (SoA) organism storage with generational entity handles (`eid_handle_t`) and zero per-tick heap allocations.
  - Deterministic **PCG32** PRNG with 6 independent subsystem streams and FNV-1a 64-bit canonical state hashing.
  - Portable C17 worker thread pool (`Win32` / `pthreads`) with bit-for-bit deterministic parallel sensing & movement.
- **Multi-Field 2D World**:
  - Continuous 2D space (`toroidal`, `reflective`, `bounded`) with spatially distributed **Nutrients**, **Temperature**, **Toxicity**, and **Chemical Pheromones**.
  - Numerically stable double-buffered explicit 2D 5-point diffusion (`0 <= lambda <= 0.20` via automatic substepping), decay, and logistic regeneration.
- **Full Ecology, Genetics & AI**:
  - **18 evolvable genes** with Gaussian/rare-large mutation, single-point/uniform/weighted crossover, and normalized weighted Euclidean genetic distance.
  - Live **toroidal uniform spatial grid** powering local neighbour sensing, **predator-prey dynamics**, **chemical pheromone signalling**, **toxicity stress**, and **emergent speciation**.
  - **Utility-based autonomous AI** (`Wander`, `Forage`, `Flee`, `Hunt`, `Follow Signal`, `Reproduce`, `Rest`) + lightweight **evolvable neural network** (`8 -> 6 -> 4`).
  - **Evolutionary analytics**: Shannon species entropy, trait correlations, and emergence event flags.
- **Real-Time OpenGL 4.5 + GLSL + Dear ImGui Workstation**:
  - Procedural SDF bioluminescent cellular organisms via GPU instancing (`glDrawArraysInstanced`) and 4 dynamic `GL_R32F` environmental field textures with toggleable layers.
  - Interactive tools: **Inspect & Camera Follow**, **Paint Food**, **Drop Toxicity**, **Spawn Herbivore**, **Spawn Predator**, plus live **Organism Inspector**, **Phylogenetic Species Tree**, **Evolution Dashboard**, and **Disturbance Triggers**.
- **Persistence & Experimentation**:
  - Live **SQLite3** streaming (`--sqlite run.db` or GUI toggle), PostgreSQL & SQLite schemas (`database/schema/`), recursive CTE lineage queries (`database/queries/`), versioned binary checkpoints (`EID2`), JSON experiment presets (`experiments/`), built-in multi-seed **batch sweep**, and **benchmark** runner.

## Building (Single Unified Executable)

```powershell
# With vcpkg (enables OpenGL 4.5 + GLFW + GLAD + Dear ImGui + Live SQLite3):
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DEIDOLON_BUILD_TESTS=OFF
cmake --build build --config Release
```

This produces **one singular executable**: `build/Release/eidolon.exe`.

To run the full automated test suite (9 CTest executables):

```powershell
cmake -S . -B build_tests -DEIDOLON_BUILD_TESTS=ON
cmake --build build_tests --config Release
ctest --test-dir build_tests -C Release --output-on-failure
```

## Usage (`eidolon.exe`)

```powershell
# Launch the interactive OpenGL + Dear ImGui Research Workstation
.\build\Release\eidolon.exe

# Run headless from a JSON experiment preset with live SQLite recording
.\build\Release\eidolon.exe run --config experiments\default.json --ticks 1000 --sqlite run.db --csv run.csv

# Run a multi-seed batch sweep
.\build\Release\eidolon.exe sweep --seeds 5 --ticks 500 --csv sweep.csv

# Run the built-in multithreaded benchmark
.\build\Release\eidolon.exe benchmark --threads 4
```

## Measured Performance (MSVC 19.44 Release, 4 Threads, Full Ecology + Spatial Grid + Speciation + Utility AI)

| Initial Pop | Final Pop | Ticks | Avg Tick | P95 Tick | Throughput |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 200 | 644 | 150 | 0.893 ms | 2.000 ms | **1,119.4 ticks/s** |
| 1,000 | 502 | 150 | 1.220 ms | 3.000 ms | **819.7 ticks/s** |
| 4,000 | 4,221 | 80 | 3.987 ms | 7.000 ms | **250.8 ticks/s** |

## Documentation

- [Architecture](docs/architecture.md)
- [Mathematical Models](docs/mathematical-models.md)
- [Changelog](CHANGELOG.md)
- [Contributing](CONTRIBUTING.md)

## License

MIT — see [LICENSE](LICENSE).
