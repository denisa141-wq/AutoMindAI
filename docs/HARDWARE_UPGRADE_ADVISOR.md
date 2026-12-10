# Hardware Upgrade Advisor

## Role in AutoMindAI

Hardware Upgrade Advisor is a mandatory core capability. It consumes hardware inventory, runtime capability data and sustained workload telemetry. It complements (and does not replace) the adaptive runtime profile selector.

## Responsibilities

- Explain which measured resource is limiting the current workload.
- Compare candidate upgrades supplied by a trusted hardware catalog or explicit user input.
- Rank compatible candidates by estimated performance gain per unit cost.
- State uncertainty and missing evidence instead of fabricating compatibility, prices or benchmark results.
- Explain a no-purchase alternative, such as reducing MetaHuman texture quality, render scale, effects or animation rate.

## Data flow

1. Platform collectors identify CPU, GPU, VRAM, RAM, storage, driver and power capabilities.
2. Runtime monitoring samples resource pressure while the target workload is running.
3. The advisor identifies a bottleneck only when at least two telemetry fields are valid and pressure is sustained.
4. Candidate upgrades are filtered to compatibility-verified entries with positive estimated gain and known positive cost.
5. Remaining candidates are ranked by estimated performance gain divided by estimated cost, weighted toward the measured bottleneck.
6. The user receives the evidence, assumptions, confidence and a reversible software-quality alternative.

## Safety and accuracy

- A single instantaneous utilization sample must not trigger a hardware replacement recommendation.
- Unknown values remain unknown; do not infer VRAM use from total GPU memory or claim a performance gain without benchmark/catalog evidence.
- Compatibility must include motherboard/socket/BIOS, PSU capacity and connectors, case clearance, memory type and platform constraints where applicable.
- Do not purchase components, overclock, change firmware, alter drivers or modify power/thermal protections automatically.
- Hardware inventory remains local unless the user explicitly enables sharing.
- Diagnostics, ECU transactions, backup and data-integrity work have priority over avatar rendering and optional AI workloads.

## MetaHuman integration (next stage)

The advisor will publish a quality budget to the Unreal companion. The controller will map the budget to supported scalability settings: screen percentage, texture pool, shadow quality, effects, hair/strand mode, animation update rate and optional rendering features. It must use supported Unreal scalability APIs/configuration and preserve a safe fallback. It must not claim that a GPU is MetaHuman-capable based on VRAM alone.

## Current implementation

The portable C++ assessment function ranks only caller-supplied candidates. It requires sustained telemetry and filters unverified compatibility, missing prices and non-positive performance estimates. Native Windows inventory/telemetry, trusted component catalog, price feeds, benchmark database, GUI reporting and Unreal quality control remain subsequent implementation tasks.
