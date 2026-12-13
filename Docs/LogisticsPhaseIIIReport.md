# Logistics Phase III verification

The feature branch starts from Phase II commit `164c1e0`. The two prior
handoff patches were already in its history. The delivery consists of
incremental accounting, network, regional economy, difficulty, Atlas,
gameplay and verification commits.

## Implementation and configuration

| Area | Source and behavior |
| --- | --- |
| Operating ledger | `ContractRuntime.cpp`, `EconomyModel.h` and `ContractSaveData.h` debit new legs once, preserve legacy accounting and allow one pickup on operator credit. |
| Network | `ContractRuntime.cpp` uses installed FreightCatalog nodes for geodesic routes and an on-demand JSON export. The terminal suggests a nearest-neighbor order. |
| Regional economy | `RegionalIndustry.inl` advances input-limited recipes, consumption, explicit imports and NPC cargo on a fixed tick. Reservations and deliveries update free stock and next demand. |
| Difficulty and telemetry | `LogisticsQuotes.cpp`, `SurveyMode.cpp` and `NavigationBook.cpp` show the five difficulty factors, market reason, cargo requirements and cash versus attributed cost. The flight observer samples sustained acceleration. |
| Developer tools | `Tools/EconomyLab/` handles exported routes, up to 1,000 careers, confidence estimates and six one-at-a-time sensitivity controls. `Tools/LogisticsAtlas/` plots facilities by geographic coordinate and runs the regional timeline using the shared configuration. |

Configuration version 2 keeps the 50 cargo prices, career levels and
introductory Aster reference quote. It adds industry recipes, accounting
options and acceleration exposure settings. The default empty-flight
charges now use the same leg model as loaded flight.

## Tests executed

- Portable C++ compiled against 103 JavaScript quote and settlement vectors.
  A separate accounting-sequence check matched empty and loaded debits,
  current and legacy settlement, and the five-variable difficulty score.
- The seeded synthetic benchmark sampled 70,000 offers over seven strategies.
  Seed determinism, seed sensitivity, zero capital with and without recovery
  credit, and explicit return costs were checked.
- The network fixture sampled 10,000 draws over 200 careers. It checked
  feasibility, a change in player location, ordered stops and input validation.
- The industry fixture ran 1, 7, 30, 90 and 365 days. Every observed node
  balance stayed within range and aggregate goods reconciled with production,
  consumption, imports and cargo held in NPC transit. All five horizons had
  57 node/cargo shortages in the nine-node fixture. The simulation demonstrates
  conservation. It also exposes persistent shortages under the configured NPC
  dispatch capacity.
- Browser module syntax and Git patch whitespace were checked.

### Synthetic comparison

Same seed and seven player strategies as Phase II. Reported income is CR per
simulated real hour. The revision changes empty-leg travel time and replaces
the return surcharge with a separate leg. These are model results.

| Strategy | Phase II synthetic | Phase III synthetic |
| --- | ---: | ---: |
| Beginner | 599.94 | 497.51 |
| Conservative | 1111.14 | 976.77 |
| Experienced | 2730.49 | 2534.78 |
| Profit Maximizer | 4050.95 | 4098.24 |
| Batch Delivery | 3997.70 | 4003.90 |
| Exploration-Oriented | 1353.99 | 1221.14 |
| Random Selection | 1211.97 | 1059.24 |

### Performance observations

Sparse synthetic JavaScript graphs and ten economic ticks per measurement.
These measure the offline tool. They do not measure Unreal database load,
memory, save latency, or dense export latency.

| Nodes | Edges | Mean industry tick | JSON snapshot |
| ---: | ---: | ---: | ---: |
| 162 | 1134 | 0.80 ms | 226,584 B |
| 500 | 3500 | 1.95 ms | 700,718 B |
| 1000 | 7000 | 2.09 ms | 1,402,081 B |

## Native validation and remaining work

UE 5.8.4 and the Windows Development executable were unavailable. Compilation,
packaging, native logistics tests, Aster delivery and restart, multi-contract
play, and navigation, flight and landing regressions were unexecuted. Compiler
errors, runtime warnings and native regressions are undetermined. The runtime
includes tests for loaded and empty accounting, shared cost, route feasibility,
production, migration and save/restore.

```powershell
$game = '.\Build\Native\Windows\StarProject.exe'
& $game '-ExecCmds=Automation RunTests StarProject.Logistics' '-TestExit=Automation Test Queue Empty' -log
& $game '-SurveyTestProfile=AsterDeliveryPhaseIII' '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
& $game '-SurveyTestProfile=AsterDeliveryPhaseIII' '-VerifyDeliveryRestart' '-ExecCmds=Automation RunTests StarProject.Missions.DeliveryRoundTrip' '-TestExit=Automation Test Queue Empty' -log
```

A real-network economic baseline, a calibrated proposal, and native
observations require a native network export and gameplay telemetry. The
offline fixture is synthetic. Complete deterministic gameplay replay across
native and JavaScript inventory, insurance, custody, and market state was
outside the executed comparison. The Atlas timeline models background
industry and NPC moves from the snapshot. Active player reservations and
interventions are handled by the game. The freight provider covers surface
flight. Orbital and multimodal rollout is gated on validating Meridian.
