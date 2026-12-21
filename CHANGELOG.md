# Changelog

All notable changes to **Eidolon** will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.3.1] - 2026-12-21

### Performance — CPU AVX2/Multi-Core & OpenGL 4.5 Persistent GPU Pipeline (60 FPS)
- **AVX2 SIMD & Auto-Detected Worker Threads** (`CMakeLists.txt`, `eidolon/core/thread_pool.h`, `src/core/thread_pool.c`):
  - Enabled `/O2 /Oi /Ot /arch:AVX2` on MSVC Release builds (`-O3` on GCC/Clang) and added `eid_hardware_concurrency()` so the GUI workstation automatically scales across all physical/logical CPU cores.
- **Parallel Flora Regeneration & Fast Realtime Analytics** (`src/world/world.c`, `src/core/simulation.c`):
  - Added bit-deterministic `eid_world_regenerate_nutrients_parallel()` over grid rows, tuned parallel chunk size to `64`, and added `fast_realtime_mode` (computing full 33-gene variance and FNV state hash every 10 ticks in GUI mode).
- **Zero-Stall OpenGL 4.5 GPU Pipeline & 60 FPS Frame Budget** (`src/ui/gui_app.cpp`):
  - Exported `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` for automatic discrete GPU selection.
  - Upgraded `inst_vbo` to triple-buffered persistent coherent mapped storage (`glBufferStorage` + `GLsync` fences + `glDrawArraysInstancedBaseInstance`), cached all uniform locations, skipped redundant static/paused field texture uploads, added shader early-outs, and added an adaptive `10.5 ms` 60 FPS simulation frame budget.

## [2.3.0] - 2026-12-21

### Added — Thermodynamic Conservation, Multi-Species Flora, Circadian Torpor, Cultural Memory & Geological Epochs
- **Thermodynamic Symbiosis & Parasitism Conservation** (`src/core/simulation.c`, `src/ecology/disturbances.c`):
  - Enforced strict energy conservation in mutualistic symbiosis (`0.92x` transfer, non-symbiont hosts only) and macro-parasitism (`0.85x` transfer), plus total-prey Holling Type III functional response.
- **Multi-Species Flora, Seed Dispersal & Pollination** (`eidolon/world/world.h`, `src/world/world.c`, `src/ui/gui_app.cpp`):
  - Added hardy `shrubs` and seasonal `fruits` fields with grazer seed dispersal, symbiont pollination, and GLSL fruiting canopy rendering.
- **Circadian Sleep, Cold Torpor & Activity Phase** (`eidolon/genetics/genome.h`, `eidolon/organism/organism.h`, `src/ui/gui_app.cpp`):
  - Added `EID_GENE_ACTIVITY_PHASE` (33rd gene: nocturnal/crepuscular/diurnal) and `sleep_state` (`Awake`, `Sleeping`, `Torpor`) with basal ATP savings and visual dimming.
- **Spatial Memory & Cultural Social Learning** (`eidolon/organism/organism.h`, `src/core/simulation.c`):
  - Added food and danger spatial memories inherited vertically via `parental_care` and shared horizontally among social conspecifics.
- **Geological Epochs, Sea-Level Shifts & Volcanism** (`eidolon/world/world.h`, `src/world/world.c`, `src/persistence/checkpoint.c`):
  - Added long-term glacial/interglacial `epoch_temp_offset`, dynamic `sea_level` shorelines, and periodic volcanic ash/CO2 pulses persisted in `EID11` checkpoints.

## [2.2.0] - 2026-12-21

### Added — Evolving Morphology, NEAT Synapse Topology, Microbes, River Currents & Weather Fronts
- **32-Gene Genome with Evolving Morphology & Vision Cone** (`eidolon/genetics/genome.h`, `src/genetics/genome.c`, `src/core/simulation.c`):
  - Added `EID_GENE_SEGMENTS` (`1.0..5.0`), `EID_GENE_FIN_SIZE` (`0.0..1.0`), and `EID_GENE_FOV_ANGLE` (`0.25..1.0`).
  - Fins boost aquatic swim thrust and agility while incurring terrestrial drag; segments add body mass/armor visuals; evolved FOV replaces fixed predator vision cones with sensory ATP scaling.
- **NEAT-Style Synapse Topology Evolution** (`eidolon/behaviour/neural_network.h`, `src/behaviour/neural_network.c`):
  - Added `mask_ih`, `mask_hh`, `mask_ho`, and `active_synapses` (`<= 108`) with structural add/prune mutations (`0.04` probability), mask crossover, and `0.0025 * active_synapses` ATP metabolic upkeep.
- **Soil Microbes, Downhill River Currents & Moving Weather Fronts** (`eidolon/world/world.h`, `src/world/world.c`, `src/persistence/checkpoint.c`):
  - Added `microbes` decomposer biomass (accelerates carrion mineralization), downhill `flow_x`/`flow_y` water currents (advects phytoplankton and gently drifts swimmers), and moving `storm_x`/`storm_y`/`storm_radius` rain fronts boosting local flora growth; persisted in `EID7` checkpoints.
- **Multi-Segment Procedural GLSL Anatomy & Weather Rendering** (`eidolon/rendering/render_state.h`, `src/ui/gui_app.cpp`):
  - Added `segments` and `fin_size` GPU instance attributes (`locations 15–16`) rendering articulated multi-segment SDF spines and fluttering lateral fins, plus `tex_microbes`, `u_storm` rain bands, and Inspector readouts (`Segments`, `Fins`, `FOV`, `Synapses`).

## [2.1.0] - 2026-12-21

### Added — Deep Branched Family Trees, Cladogram & Trait-Space Mutation Graphs, and Phenotypic Plasticity
- **O(children) Multi-Generation Lineage Graph** (`eidolon/analytics/lineage.h`, `src/analytics/lineage.c`):
  - Expanded ring buffer to `262,144` entries with intrusive `child_head`/`next_sibling` links and per-birth `mutated_gene` + `mutated_delta` tracking.
- **Deep Family Tree & Recursive Mutation Graph Windows** (`src/ui/gui_app.cpp`):
  - Added dedicated zoomable/pannable **Deep Family Tree (Pedigree)** window tracing up to 5 ancestor generations (diploid parents/grandparents) and up to 4 descendant generations with non-overlapping subtree layout and click-to-focus.
  - Upgraded **Phylogenetic & Mutation Graph** with DFS-ordered **Recursive Cladogram** (up to 256 clades, Bezier forks, inline mutation badges) and **2D Adaptive Radiation (Trait Space)** tab with selectable gene axes and ancestor→descendant arrows.
- **Phenotypic Plasticity & Epigenetics** (`eidolon/organism/organism.h`, `src/core/simulation.c`, `src/ecology/disturbances.c`):
  - Added within-lifetime **Thermal Acclimatization** (`acclimated_temp`) and *Daphnia*-style **Inducible Armor** (`induced_armor` triggered by alarm pheromone/fleeing), persisted in `EID6` checkpoints.

## [2.0.1] - 2026-12-21

### Changed — Closed-Cycle Lotka-Volterra Limit-Cycle Dynamics & Phase Portrait
- **Holling Type III Predation & Predator Interference** (`src/ecology/disturbances.c`, `src/core/simulation.c`):
  - Replaced hard low-density refuge cutoff with smooth Holling Type III sigmoid functional response (`ref_k = 280`), 3.2s handling cooldown, widened predator vision cone, and Beddington-DeAngelis territorial interference (`predator_count > 90`).
  - Produces genuine counterclockwise Lotka-Volterra limit-cycle oscillations across 3,000+ ticks with all 6 guilds (`Herbivores`, `Predators`, `Scavengers`, `Symbionts`, `Parasites`, `Aquatic`) coexisting.
- **Closed-Cycle Lotka-Volterra Phase Portrait** (`src/ui/gui_app.cpp`):
  - Upgraded Tab 3 to a 1,200-sample multi-orbit phase-space canvas with `(H*, P*)` equilibrium crosshair, colour-graded trajectory, and directional arrowheads.

## [2.0.0] - 2026-12-21

### Added — Planetary Biosphere, 4-Stage Lifecycle, Persistent Family Tree & Eltonian Balance
- **29-Gene Genome & 4-Stage Biological Lifecycle** (`eidolon/genetics/genome.h`, `eidolon/organism/organism.h`):
  - Added `EID_GENE_AQUATIC`, `EID_GENE_VENOM`, and `EID_GENE_PARENTAL_CARE`.
  - Added `eid_life_stage_t` (`Embryo`, `Juvenile`, `Adult`, `Elder`) with stationary hatching, juvenile growth, adult reproduction, and elder senescence.
- **Planetary World & Biogeochemical Cycles** (`eidolon/world/world.h`, `src/world/world.c`):
  - Added aquatic **Phytoplankton** blooms in water basins, fast-decaying **Alarm Pheromone**, and global **O₂ / CO₂** photosynthesis–respiration coupling + seasonal **Rainfall**.
  - Added physical **Mountain Ridges** (impassable deflection barriers) and **Aquatic vs. Terrestrial** habitat specialization.
- **Self-Balancing Eltonian Pyramid, Herding & Parental Care** (`src/core/simulation.c`, `src/ecology/disturbances.c`):
  - Added Lindeman trophic tax on carnivores (`1.35x` basal metabolism), 6.0s hunting cooldown, forward predator vision cones, social grazer herding, low-density prey refuge, and adult-to-juvenile nursing (`parental_care`).
- **Persistent Dead-Organism Inspector & Family Tree** (`src/ui/gui_app.cpp`):
  - Selecting an organism now keeps both the **Inspector** and **Family Tree (Pedigree)** open after death via `selected_org_id`, displaying `[DECEASED]`, birth/death ticks, lived duration, cause of death, and clickable living offspring.

## [1.3.0] - 2026-12-21

### Added — Self-Sustaining Multi-Species Food Web, Symbiosis & Parasitism
- **26-Gene Genome & Co-Relationships** (`eidolon/genetics/genome.h`, `eidolon/ecology/food_web.h`):
  - Added `EID_GENE_SYMBIOSIS` (mutualistic cleaner/pollinator: cures host pathogens, boosts local flora, shares energy) and `EID_GENE_PARASITISM` (non-lethal host energy-siphoning).
  - Added pre-allocated `eid_food_web_t` tracking inter-species `PREDATION`, `SYMBIOSIS`, and `PARASITISM` edges + live spatial arcs.
  - Seeded 6 ecological guilds: Agile Camouflaged Grazers, Armored Grazers, Carnivore Predators, Detritivore Scavengers, Mutualistic Symbionts, and Macro-Parasites.
- **Self-Sustaining Ecological Equilibrium**:
  - Added per-predator `hunt_cooldown` (4.5s handling/digestion refractory period), vegetation cover refuge, and low-density prey evasion protection—preventing total prey wipeout and sustaining multi-species coexistence across 3,000+ ticks while still allowing extinction under drastic catastrophe.
- **GUI Food Web & Relationship Visualization** (`src/ui/gui_app.cpp`):
  - Added toggleable **World-Space Relationship Arcs** (crimson predation, emerald symbiosis, violet parasitism).
  - Added **Tab 5: Food Web & Relationships** interactive circular species interaction graph + `Symbiont` and `Parasite` spawn brushes.

## [1.2.0] - 2026-12-21

### Added — Visual Overhaul, Interactive Trees & Scientific Figures
- **Anatomical Procedural GLSL Shaders** (`src/ui/gui_app.cpp`, `include/eidolon/rendering/render_state.h`):
  - Guild-specific morphology: predators with snapping mandibles, scavengers with sweeping sensory barbels, herbivores with soft ciliate membranes.
  - Visualized physiology: undulating flagella/tails, segmented dorsal chitin armor plates, glowing warm-amber gut vacuoles, camouflage desaturation, juvenile translucency, and pulsing Red Queen pathogen spores.
  - Living biome world shader: animated water caustics, fBM flora mats, alpine contours, carrion amber clusters, wispy pheromone trails, toxic miasma, and day/night twilight grading.
  - Offscreen `GL_RGBA16F` scene framebuffer with bioluminescent Bloom post-process (`Bloom Glow` slider) and world-space selected-organism HUD reticle (sensory circle, velocity arrow, hunt target line).
- **Interactive Mutation Tree & Family Pedigree** (`eidolon/genetics/speciation.h`, `eidolon/analytics/lineage.h`):
  - Zoomable `ImDrawList` **Phylogenetic Mutation Tree** showing clade lifespans, population-scaled branch thickness, hover tooltips with the exact diverging gene mutation (`dominant_gene` + delta), and click-to-highlight species filtering.
  - Pre-allocated 65,536-entry `eid_lineage_log_t` ring buffer powering the interactive 3-tier **Family Tree (Pedigree)** in the Inspector with clickable living relatives and death-cause tracking.
- **In-App & Offline Scientific Figures**:
  - Tabbed **Scientific Figures** dock: Multi-series **Trophic Dynamics**, real-time **Muller Plot** (stacked species abundance), **Lotka-Volterra Phase Portrait**, and **6-Axis Trait Radar + Shannon Entropy**.
  - Added 300-DPI publication figure generator: `tools/analysis/plot_figures.py`.

## [1.1.0] - 2026-12-21

### Added
- **Interactive OpenGL + GLFW + GLAD Viewer** (`src/rendering/viewer.c`, target `eidolon_viewer`):
  - Real-time `R32F` nutrient field heatmap with subtle grid overlay.
  - Instanced organic SDF organisms driven by live simulation state.
  - Pan/zoom camera, pause/step/reset, speed control, visualization mode switching, and click-to-inspect.
- **Dear ImGui Research Laboratory Workstation** (`ui/imgui_app.cpp`, target `eidolon_gui`):
  - Custom dark charcoal & bioluminescent teal/cyan theme.
  - Left Simulation Controls panel (playback, speed, vis modes, mutation/recycling toggles, live environmental disturbances, checkpoint save, SQL export, telemetry).
  - Right Organism Inspector panel (lineage, age, energy bar, all 18 normalized genes histogram & table).
  - Bottom Evolution Analytics panel (live rolling plots for Population, Nutrients, Mean Generation, and Genetic Variance).
- **Local vcpkg Dependencies Installed**: `glfw3`, `glad`, `imgui[core,glfw-binding,opengl3-binding]`, `sqlite3`.

## [2.3.1] - 2026-12-21

### Performance — CPU AVX2/Multi-Core & OpenGL 4.5 Persistent GPU Pipeline (60 FPS)
- **AVX2 SIMD & Auto-Detected Worker Threads** (`CMakeLists.txt`, `eidolon/core/thread_pool.h`, `src/core/thread_pool.c`):
  - Enabled `/O2 /Oi /Ot /arch:AVX2` on MSVC Release builds (`-O3` on GCC/Clang) and added `eid_hardware_concurrency()` so the GUI workstation automatically scales across all physical/logical CPU cores.
- **Parallel Flora Regeneration & Fast Realtime Analytics** (`src/world/world.c`, `src/core/simulation.c`):
  - Added bit-deterministic `eid_world_regenerate_nutrients_parallel()` over grid rows, tuned parallel chunk size to `64`, and added `fast_realtime_mode` (computing full 33-gene variance and FNV state hash every 10 ticks in GUI mode).
- **Zero-Stall OpenGL 4.5 GPU Pipeline & 60 FPS Frame Budget** (`src/ui/gui_app.cpp`):
  - Exported `NvOptimusEnablement` and `AmdPowerXpressRequestHighPerformance` for automatic discrete GPU selection.
  - Upgraded `inst_vbo` to triple-buffered persistent coherent mapped storage (`glBufferStorage` + `GLsync` fences + `glDrawArraysInstancedBaseInstance`), cached all uniform locations, skipped redundant static/paused field texture uploads, added shader early-outs, and added an adaptive `10.5 ms` 60 FPS simulation frame budget.

## [2.3.0] - 2026-12-21

### Added — Thermodynamic Conservation, Multi-Species Flora, Circadian Torpor, Cultural Memory & Geological Epochs
- **Thermodynamic Symbiosis & Parasitism Conservation** (`src/core/simulation.c`, `src/ecology/disturbances.c`):
  - Enforced strict energy conservation in mutualistic symbiosis (`0.92x` transfer, non-symbiont hosts only) and macro-parasitism (`0.85x` transfer), plus total-prey Holling Type III functional response.
- **Multi-Species Flora, Seed Dispersal & Pollination** (`eidolon/world/world.h`, `src/world/world.c`, `src/ui/gui_app.cpp`):
  - Added hardy `shrubs` and seasonal `fruits` fields with grazer seed dispersal, symbiont pollination, and GLSL fruiting canopy rendering.
- **Circadian Sleep, Cold Torpor & Activity Phase** (`eidolon/genetics/genome.h`, `eidolon/organism/organism.h`, `src/ui/gui_app.cpp`):
  - Added `EID_GENE_ACTIVITY_PHASE` (33rd gene: nocturnal/crepuscular/diurnal) and `sleep_state` (`Awake`, `Sleeping`, `Torpor`) with basal ATP savings and visual dimming.
- **Spatial Memory & Cultural Social Learning** (`eidolon/organism/organism.h`, `src/core/simulation.c`):
  - Added food and danger spatial memories inherited vertically via `parental_care` and shared horizontally among social conspecifics.
- **Geological Epochs, Sea-Level Shifts & Volcanism** (`eidolon/world/world.h`, `src/world/world.c`, `src/persistence/checkpoint.c`):
  - Added long-term glacial/interglacial `epoch_temp_offset`, dynamic `sea_level` shorelines, and periodic volcanic ash/CO2 pulses persisted in `EID11` checkpoints.

## [2.2.0] - 2026-12-21

### Added — Evolving Morphology, NEAT Synapse Topology, Microbes, River Currents & Weather Fronts
- **32-Gene Genome with Evolving Morphology & Vision Cone** (`eidolon/genetics/genome.h`, `src/genetics/genome.c`, `src/core/simulation.c`):
  - Added `EID_GENE_SEGMENTS` (`1.0..5.0`), `EID_GENE_FIN_SIZE` (`0.0..1.0`), and `EID_GENE_FOV_ANGLE` (`0.25..1.0`).
  - Fins boost aquatic swim thrust and agility while incurring terrestrial drag; segments add body mass/armor visuals; evolved FOV replaces fixed predator vision cones with sensory ATP scaling.
- **NEAT-Style Synapse Topology Evolution** (`eidolon/behaviour/neural_network.h`, `src/behaviour/neural_network.c`):
  - Added `mask_ih`, `mask_hh`, `mask_ho`, and `active_synapses` (`<= 108`) with structural add/prune mutations (`0.04` probability), mask crossover, and `0.0025 * active_synapses` ATP metabolic upkeep.
- **Soil Microbes, Downhill River Currents & Moving Weather Fronts** (`eidolon/world/world.h`, `src/world/world.c`, `src/persistence/checkpoint.c`):
  - Added `microbes` decomposer biomass (accelerates carrion mineralization), downhill `flow_x`/`flow_y` water currents (advects phytoplankton and gently drifts swimmers), and moving `storm_x`/`storm_y`/`storm_radius` rain fronts boosting local flora growth; persisted in `EID7` checkpoints.
- **Multi-Segment Procedural GLSL Anatomy & Weather Rendering** (`eidolon/rendering/render_state.h`, `src/ui/gui_app.cpp`):
  - Added `segments` and `fin_size` GPU instance attributes (`locations 15–16`) rendering articulated multi-segment SDF spines and fluttering lateral fins, plus `tex_microbes`, `u_storm` rain bands, and Inspector readouts (`Segments`, `Fins`, `FOV`, `Synapses`).

## [2.1.0] - 2026-12-21

### Added — Deep Branched Family Trees, Cladogram & Trait-Space Mutation Graphs, and Phenotypic Plasticity
- **O(children) Multi-Generation Lineage Graph** (`eidolon/analytics/lineage.h`, `src/analytics/lineage.c`):
  - Expanded ring buffer to `262,144` entries with intrusive `child_head`/`next_sibling` links and per-birth `mutated_gene` + `mutated_delta` tracking.
- **Deep Family Tree & Recursive Mutation Graph Windows** (`src/ui/gui_app.cpp`):
  - Added dedicated zoomable/pannable **Deep Family Tree (Pedigree)** window tracing up to 5 ancestor generations (diploid parents/grandparents) and up to 4 descendant generations with non-overlapping subtree layout and click-to-focus.
  - Upgraded **Phylogenetic & Mutation Graph** with DFS-ordered **Recursive Cladogram** (up to 256 clades, Bezier forks, inline mutation badges) and **2D Adaptive Radiation (Trait Space)** tab with selectable gene axes and ancestor→descendant arrows.
- **Phenotypic Plasticity & Epigenetics** (`eidolon/organism/organism.h`, `src/core/simulation.c`, `src/ecology/disturbances.c`):
  - Added within-lifetime **Thermal Acclimatization** (`acclimated_temp`) and *Daphnia*-style **Inducible Armor** (`induced_armor` triggered by alarm pheromone/fleeing), persisted in `EID6` checkpoints.

## [2.0.1] - 2026-12-21

### Changed — Closed-Cycle Lotka-Volterra Limit-Cycle Dynamics & Phase Portrait
- **Holling Type III Predation & Predator Interference** (`src/ecology/disturbances.c`, `src/core/simulation.c`):
  - Replaced hard low-density refuge cutoff with smooth Holling Type III sigmoid functional response (`ref_k = 280`), 3.2s handling cooldown, widened predator vision cone, and Beddington-DeAngelis territorial interference (`predator_count > 90`).
  - Produces genuine counterclockwise Lotka-Volterra limit-cycle oscillations across 3,000+ ticks with all 6 guilds (`Herbivores`, `Predators`, `Scavengers`, `Symbionts`, `Parasites`, `Aquatic`) coexisting.
- **Closed-Cycle Lotka-Volterra Phase Portrait** (`src/ui/gui_app.cpp`):
  - Upgraded Tab 3 to a 1,200-sample multi-orbit phase-space canvas with `(H*, P*)` equilibrium crosshair, colour-graded trajectory, and directional arrowheads.

## [2.0.0] - 2026-12-21

### Added — Planetary Biosphere, 4-Stage Lifecycle, Persistent Family Tree & Eltonian Balance
- **29-Gene Genome & 4-Stage Biological Lifecycle** (`eidolon/genetics/genome.h`, `eidolon/organism/organism.h`):
  - Added `EID_GENE_AQUATIC`, `EID_GENE_VENOM`, and `EID_GENE_PARENTAL_CARE`.
  - Added `eid_life_stage_t` (`Embryo`, `Juvenile`, `Adult`, `Elder`) with stationary hatching, juvenile growth, adult reproduction, and elder senescence.
- **Planetary World & Biogeochemical Cycles** (`eidolon/world/world.h`, `src/world/world.c`):
  - Added aquatic **Phytoplankton** blooms in water basins, fast-decaying **Alarm Pheromone**, and global **O₂ / CO₂** photosynthesis–respiration coupling + seasonal **Rainfall**.
  - Added physical **Mountain Ridges** (impassable deflection barriers) and **Aquatic vs. Terrestrial** habitat specialization.
- **Self-Balancing Eltonian Pyramid, Herding & Parental Care** (`src/core/simulation.c`, `src/ecology/disturbances.c`):
  - Added Lindeman trophic tax on carnivores (`1.35x` basal metabolism), 6.0s hunting cooldown, forward predator vision cones, social grazer herding, low-density prey refuge, and adult-to-juvenile nursing (`parental_care`).
- **Persistent Dead-Organism Inspector & Family Tree** (`src/ui/gui_app.cpp`):
  - Selecting an organism now keeps both the **Inspector** and **Family Tree (Pedigree)** open after death via `selected_org_id`, displaying `[DECEASED]`, birth/death ticks, lived duration, cause of death, and clickable living offspring.

## [1.3.0] - 2026-12-21

### Added — Self-Sustaining Multi-Species Food Web, Symbiosis & Parasitism
- **26-Gene Genome & Co-Relationships** (`eidolon/genetics/genome.h`, `eidolon/ecology/food_web.h`):
  - Added `EID_GENE_SYMBIOSIS` (mutualistic cleaner/pollinator: cures host pathogens, boosts local flora, shares energy) and `EID_GENE_PARASITISM` (non-lethal host energy-siphoning).
  - Added pre-allocated `eid_food_web_t` tracking inter-species `PREDATION`, `SYMBIOSIS`, and `PARASITISM` edges + live spatial arcs.
  - Seeded 6 ecological guilds: Agile Camouflaged Grazers, Armored Grazers, Carnivore Predators, Detritivore Scavengers, Mutualistic Symbionts, and Macro-Parasites.
- **Self-Sustaining Ecological Equilibrium**:
  - Added per-predator `hunt_cooldown` (4.5s handling/digestion refractory period), vegetation cover refuge, and low-density prey evasion protection—preventing total prey wipeout and sustaining multi-species coexistence across 3,000+ ticks while still allowing extinction under drastic catastrophe.
- **GUI Food Web & Relationship Visualization** (`src/ui/gui_app.cpp`):
  - Added toggleable **World-Space Relationship Arcs** (crimson predation, emerald symbiosis, violet parasitism).
  - Added **Tab 5: Food Web & Relationships** interactive circular species interaction graph + `Symbiont` and `Parasite` spawn brushes.

## [1.2.0] - 2026-12-21

### Added — Visual Overhaul, Interactive Trees & Scientific Figures
- **Anatomical Procedural GLSL Shaders** (`src/ui/gui_app.cpp`, `include/eidolon/rendering/render_state.h`):
  - Guild-specific morphology: predators with snapping mandibles, scavengers with sweeping sensory barbels, herbivores with soft ciliate membranes.
  - Visualized physiology: undulating flagella/tails, segmented dorsal chitin armor plates, glowing warm-amber gut vacuoles, camouflage desaturation, juvenile translucency, and pulsing Red Queen pathogen spores.
  - Living biome world shader: animated water caustics, fBM flora mats, alpine contours, carrion amber clusters, wispy pheromone trails, toxic miasma, and day/night twilight grading.
  - Offscreen `GL_RGBA16F` scene framebuffer with bioluminescent Bloom post-process (`Bloom Glow` slider) and world-space selected-organism HUD reticle (sensory circle, velocity arrow, hunt target line).
- **Interactive Mutation Tree & Family Pedigree** (`eidolon/genetics/speciation.h`, `eidolon/analytics/lineage.h`):
  - Zoomable `ImDrawList` **Phylogenetic Mutation Tree** showing clade lifespans, population-scaled branch thickness, hover tooltips with the exact diverging gene mutation (`dominant_gene` + delta), and click-to-highlight species filtering.
  - Pre-allocated 65,536-entry `eid_lineage_log_t` ring buffer powering the interactive 3-tier **Family Tree (Pedigree)** in the Inspector with clickable living relatives and death-cause tracking.
- **In-App & Offline Scientific Figures**:
  - Tabbed **Scientific Figures** dock: Multi-series **Trophic Dynamics**, real-time **Muller Plot** (stacked species abundance), **Lotka-Volterra Phase Portrait**, and **6-Axis Trait Radar + Shannon Entropy**.
  - Added 300-DPI publication figure generator: `tools/analysis/plot_figures.py`.

## [1.1.0] - 2026-12-21

### Added — Biological Realism & Multi-Species Coexistence Update
- **Diploid 24-Gene Genetics & Sexual Reproduction**:
  - Expanded genome to 24 genes (`optimal_temp`, `armor`, `camouflage`, `immunity_locus`, `detritivory`, `growth_rate`).
  - Added diploid homologous allele pairs (`eid_diploid_genome_t`) with meiosis, recombination, and reproductive isolation via mate genetic-compatibility threshold.
- **Ontogeny, Gut Digestion & Thermal Performance Curves**:
  - Offspring hatch as juveniles (`45%` size) and invest surplus energy to grow to maturity (`78%+`) before reproducing.
  - Added finite-rate gut digestion queue (`gut_food`) and asymmetric biological Thermal Performance Curves (TPC).
- **True Multi-Trophic Coexistence & Planetary Climate**:
  - Strict trophic specialization: carnivores cannot graze plants, herbivores graze light/moisture-grown biomass, and scavengers/detritivores feed on decaying **Carrion** corpses.
  - Procedural fBM **Elevation** and **Moisture** maps plus **Day/Night** and **Seasonal** climate cycles.
- **Red Queen Pathogens & Immunity**:
  - Genotype-specific pathogen transmission (`immunity_locus` vs `pathogen_antigen`) with acquired `immune_memory` preventing single-species monocultures.
- **Evolved Recurrent Neural Brains**:
  - Upgraded `eid_neural_net_t` to recurrent working-memory topology (`8 + 6 -> 6 -> 4`) with crossover/mutation, toggleable live in the GUI.
- **Anatomical OpenGL 4.5 / GLSL Shaders**:
  - Added Terrain contour/water base, Carrion layer, Day/Night ambient lighting, Armor chitin rims, and pulsing Pathogen infection auras.

## [1.0.0] - 2026-12-21

### Added
- **Singular Unified Executable (`eidolon.exe`)**: Launches the interactive OpenGL 4.5 + Dear ImGui Research Workstation by default, and supports `run`, `sweep`, and `benchmark` CLI modes.
- **Full Live Ecology in `eid_simulation_step()`**:
  - Wired `eid_spatial_grid_t`, `eid_ecology_resolve_predation()`, `eid_species_registry_t`, `eid_utility_evaluate()`, and `eid_analytics_compute()` directly into every tick.
  - Added **Toxicity** and **Chemical Pheromone** scalar fields with stable diffusion, decay, organism pheromone emission, and toxicity resistance/damage.
  - Added portable C17 **worker thread pool** (`src/core/thread_pool.c`) with bit-for-bit deterministic parallel sensing & movement.
- **Real-Time OpenGL 4.5 + GLSL + Dear ImGui Workstation** (`src/ui/gui_app.cpp`):
  - Dynamic `GL_R32F` field textures with toggleable Nutrient, Toxicity, Pheromone, and Temperature shader layers.
  - GPU-instanced procedural SDF organism rendering with 12 visualization modes.
  - Interactive tools: Inspect + Camera Follow, Paint Food, Drop Toxicity, Spawn Herbivore, Spawn Predator.
  - Panels: Lab Controls, Organism Inspector (all 18 genes), Phylogenetic Species Tree, and Evolution & Ecology Dashboard.
- **Live SQLite3 Persistence** (`src/persistence/sqlite_store.c`): Streams live snapshots and species lineage records directly to `.db` files from both GUI and CLI (`--sqlite`).
- **Autonomous Intelligence** (`eidolon/behaviour/`):
  - Lightweight fixed-topology evolvable neural network (`8 -> 6 -> 4`, 82 floats, `tanh` activations) with deterministic initialization, mutation, and inference.
  - Utility-based decision engine scoring `WANDER`, `FORAGE`, `FLEE`, `HUNT`, `FOLLOW_SIGNAL`, `REPRODUCE`, and `REST`.
- **Ecological Disturbances & Predation** (`eidolon/ecology/disturbances.h`, `src/ecology/disturbances.c`):
  - Configurable `RESOURCE_COLLAPSE`, `NUTRIENT_INFLUX`, and `TEMP_SHIFT` disturbances.
  - Predator-prey interaction resolution with feeding-preference threshold, size check, attack energy cost, and probabilistic capture/escape.
- **Experimental Framework & Offline Analysis**:
  - C JSON config loader, multi-seed batch sweep runner, and built-in benchmark (`src/experiment/batch.c`).
  - Experiment presets: `experiments/default.json`, `experiments/resource_scarcity.json`, `experiments/mutation_sweep.json`.
  - Offline Python analysis & SQLite ingestion utility: `tools/analysis/analyze_run.py`.
- **Tests**:
  - Added `test_ecology_ai` and 4-thread determinism verification in `test_simulation` (9/9 CTest suites).

## [0.2.0] - 2026-12-21

### Added
- **GLSL 4.50 Shader Pipeline** (`shaders/`):
  - Procedural noise (`common/noise.glsl`), SDF primitives (`common/sdf.glsl`), and scientific palettes (`common/colour.glsl`).
  - Instanced organic organism shaders (`organism/organism.vert`, `organism/organism.frag`).
  - Multi-layer environmental field heatmap (`environment/field.vert`, `environment/field.frag`) and glow post-process (`effects/bloom.frag`).
- **Render State & Camera** (`eidolon/rendering/render_state.h`, `src/rendering/render_state.c`):
  - Packed GPU instance buffer builder, 12 visualization modes, pan/zoom camera transforms, and organism picking.
- **Expanded Genetics & Speciation**:
  - Expanded genome to 18 evolvable genes with single-point, uniform, and weighted crossover.
  - Incremental emergent speciation registry (`eidolon/genetics/speciation.h`, `src/genetics/speciation.c`).
- **Evolutionary Analytics Engine** (`eidolon/analytics/analytics.h`, `src/analytics/analytics.c`):
  - Shannon species entropy, per-gene mean/variance, Pearson trait-vs-offspring correlation, and emergence event flags.
- **Spatial Partitioning Grid** (`eidolon/spatial/spatial_grid.h`, `src/spatial/spatial_grid.c`):
  - Toroidal-aware uniform grid using flat linked-list arrays with zero per-tick allocations.
- **SQL Research Schemas & Persistence**:
  - PostgreSQL schema (`database/schema/001_initial_schema.sql`), SQLite portable schema (`database/schema/001_sqlite_schema.sql`), and analytical/recursive CTE queries (`database/queries/lineage_and_analytics.sql`).
  - Versioned binary checkpoints (`EID1`, hash-verified save/load for resume & branching) and SQL snapshot export (`src/persistence/checkpoint.c`).
  - CLI flags: `--save-checkpoint`, `--load-checkpoint`, `--export-sql`.
- **Benchmarks & Tests**:
  - Added `eidolon_bench` (`benchmarks/bench_sim.c`) and tests `test_spatial`, `test_analytics`, and `test_checkpoint` (8/8 passing).
- **CI/CD & Repository Standards**:
  - GitHub Actions matrix CI for Linux (GCC/Clang + Debug/Release + ASan/UBSan smoke) and Windows (MSVC).
  - Added `LICENSE` (MIT), `CONTRIBUTING.md`, `CHANGELOG.md`, and `.clang-format`.

## [0.1.0] - 2026-12-21

### Added
- Core C17 simulation engine (`eidolon_core`) and CMake build system.
- Deterministic PCG32 PRNG with 6 independent subsystem streams.
- Linear arena allocator, generational entity handle pool, fixed-timestep accumulator, and FNV-1a 64-bit state hashing.
- Continuous 2D world with toroidal/reflective/bounded boundaries, nutrient & temperature fields, Gaussian resource clusters, explicit 2D 5-point diffusion with automatic substepping (`0 <= lambda <= 0.20`), and logistic regeneration.
- 12-gene evolvable genome with deterministic Gaussian mutation and normalized weighted Euclidean distance.
- Structure-of-Arrays (SoA) organism store and phased fixed-timestep simulation loop.
- Headless CLI (`eidolon run`) with CSV export and initial 5/5 CTest suite.
- Architecture and mathematical modeling documentation.
