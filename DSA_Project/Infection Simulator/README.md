# Infection Simulator

An interactive SEIRS-based epidemic sandbox that renders a 3D small-world network and lets you tune COVID-like parameters in real time. The simulator combines demographic heterogeneity, household clustering, community gatherings, and external reseeding to recreate realistic pandemic dynamics.

## Model Highlights

- **Population & Demographics:** Each node belongs to one of three age groups (child, adult, elderly) with distinct susceptibility, contact, and recovery modifiers. Superspreader factors are sampled from a gamma distribution, so a few nodes can dominate transmission.
- **Network Construction:** Starts from a Watts–Strogatz small-world graph, then enforces household cliques and assigns stochastic edge weights. Resulting mean degree stays near six, matching many respiratory disease studies.
- **Households & Gatherings:** Strong intra-household links capture intense transmission, while periodic gathering clusters (size ≈12, every 14 days by default) mimic schools, offices, or events.
- **Adaptation:** Slow rewiring and mutation of edges represent behavioral change and mobility shifts over long horizons.
- **SEIRS Progression:** Nodes move through Susceptible → Exposed → Infectious → Recovered → Susceptible with configurable incubation, infectious, and immunity durations.
- **External reseeding:** Low-rate reseed interval/count maintains endemic persistence, modeling travel-related introductions. Setting both to zero reproduces closed-border scenarios.

## Default COVID-like Parameters

| Parameter | Value | Notes |
| --- | --- | --- |
| Population | 1000 agents | Adjustable between 200–5000 |
| Initial infected | 5 agents | Seeds the first wave |
| Infection probability (β) | 0.30 per infectious contact | Higher values intensify transmission |
| Incubation period | 5 days | Approximate SARS-CoV-2 median |
| Infectious duration | 7 days | Captures presymptomatic + symptomatic shedding |
| Immunity duration | 120 days | Waning immunity reopens susceptibles |
| Reseed interval | 45 steps | Frequent imported cases keep the tail alive |
| Reseed count | 10 agents | Number of imported infections per event |

Use the **Use COVID defaults** button in the control panel to snap back to these values at any time.

### Adjustable (slider) parameters

| Control | Range | What it changes |
| --- | --- | --- |
| Population | 200 – 5000 agents | Size of the WS network before household reinforcement. All other slider ranges are clamped dynamically to this value. |
| Initial infected | 1 – population‑1 agents | Seeds the outbreak before the first timestep. |
| β (per contact) | 0.01 – 0.50 | Per-edge infection probability per day; effectively scales R₀ when the graph is unchanged. |
| Incubation (days) | 1 – 14 | σ⁻¹, time spent exposed before becoming infectious. |
| Infection duration (days) | 2 – 28 | γ⁻¹, how long nodes remain infectious. |
| Immunity duration (days) | 50 – 1200 | ω⁻¹, time before recovered nodes re-enter S. |
| Reseed interval (steps) | 0 – 1000 | Frequency of imported cases. Zero disables external pressure. |
| Reseed count (agents) | 0 – 200 | Number of agents infected at each reseed event. |

Changes only take effect after pressing **Apply & Restart**, which rebuilds the network and reinitializes the SEIRS simulation with the pending slider values.

### Scenario presets

The **Scenario presets** cards in the control panel instantly load curated parameter sets:

| Name | Key parameters |
| --- | --- |
| COVID – Early | Uses the default table above: β=0.30, incubation 5, infectious 7, immunity 120, reseed every 45 steps with 10 cases. |
| Delta Surge | Higher transmissibility and reseeding: β=0.38, incubation 4, infectious 8, immunity 180, reseed every 30 steps with 18 cases. |
| School reopening | Smaller population (800), β=0.26, incubation 4, infectious 6, immunity 150, reseed every 20 steps with 12 cases, and 12 initial infections. |

Use the preset cards to jump between “storylines”, or click **Use COVID defaults** to return to the standard baseline even after heavy tweaking.

### Fixed structural settings

Some lower-level knobs live in code and remain constant during an interactive run:

- Watts–Strogatz generator with degree 6 and rewiring probability 0.05 (see `src/main.cpp`).
- Households sampled from empirical size distribution, then reinforced into cliques with edge weight 1.5.
- Community edge weights sampled uniformly 0.15–0.6; household edges pinned at 1.5.
- Gatherings of 12 agents every 14 steps with connection probability 0.5 and infection boost 0.15.
- Network adaptation (rewire_fraction = 0.001, mutation_edges = 1) to mimic slow behavioral shifts.
- Demographics: 25% children, 55% adults, 20% elderly with different susceptibility/contact/recovery factors and gamma-distributed superspreader multipliers.

## Controls & UI

- `Pause/Resume` toggles automatic stepping, `Apply & Restart` rebuilds the whole simulation using current slider values.
- Sliders adjust population size, initial infections, β, incubation/infectious/immunity durations, and reseeding settings.
- Scenario presets: the "Scenario presets" panel instantly loads **COVID – Early**, **Delta Surge**, or **School reopening** parameter bundles with descriptive subtitles so you can compare dynamics quickly.
- Infection trend sparkline in the lower-right corner tracks active infections over the last ~160 steps and annotates max/current counts for quick inspection.
- Camera: `LMB` rotate, `RMB` pan, `Mouse wheel` zoom, `R` reset view.
- Keyboard: `Space` pause, `S` single-step when paused, `T` cycle UI themes.

## Run-to-Completion Behavior

By default the app halts automatically once the pandemic ends (no exposed or infectious nodes remain). Raise `maxTimesteps` or enable `forceFullDuration` inside `main.cpp` if you prefer fixed-length runs regardless of epidemic status.

## Epidemiological Summary Terms

Displayed at the bottom-left when a run ends:

- **Mean degree:** Average number of contacts per agent in the final network.
- **Peak infectious count / fraction:** Maximum concurrent infectious nodes and the time step of that peak.
- **Epidemic duration (steps):** Last executed time step; may be less than the configured maximum if the outbreak dies out.
- **Final attack rate:** Fraction of the population that was infected at least once (`1 - S_final / population`).
- **Final counts S/E/I/R:** Remaining susceptible, exposed, infectious, and recovered agents when the run stopped.
- **Structural R₀ estimate:** β × mean degree × infectious duration — a topology-driven reproduction number.
- **Growth-based R₀:** Derived from the early exponential growth rate of infections; highlights mismatches between structure and realized spread.
- **Wave count:** Number of statistically significant infection peaks. The dynamic threshold equals `max(5, population/50)`.

## Building & Running

```cmd
cmake -S "Infection Simulator" -B "Infection Simulator\build"
cmake --build "Infection Simulator\build"
"Infection Simulator\build\GraphSim.exe"
```

Prerequisites: a C++20 compiler (tested with MinGW g++), CMake ≥3.26, and SFML 3.x headers/libs. Fonts are auto-loaded from `config/DejaVuSans.ttf` or Windows system fonts.

## Extending

- Adjust `NetworkAdaptationSettings` or `ExternalSeedingSettings` in `src/main.cpp` for different policy scenarios.
- Implement alternative graph generators (e.g., BA or ER) in `src/models/` and swap them into the builder.
- Add new telemetry stats by extending `SimulationTelemetry` and `epi::EpidemiologicalSummary`.
