# Freight Gameplay Step 05 — Active Jobs

## Aster workflow

Accept an offer at its origin through the existing freight terminal. The
operational projection appears immediately after the acceptance transaction.
It lists the next required action, cargo progress, applicable deadlines, and
the estimated sequence of stops. Load and deliver packages through the existing
terminal controls. Their custody records provide completion evidence. The
existing inspection and settlement code closes a completed contract.

The terminal can save a proposed plan and move a planned stop earlier if the
new order is feasible. A plan update checks its current revision. Priority can
be raised or reset without affecting the contractual deadlines. Selecting or
tracking a job does not complete an objective.

The terminal can export `Saved/Logistics/active-jobs.json`. To inspect that file,
serve the project with `python3 -m http.server 8000`, open the Freight Market at
`http://localhost:8000/Tools/FreightMarketUI/`, select **Active jobs**, and import
the snapshot. Both the imported data and the example are read-only. The Active
Jobs Lab has a separate local fixture for experimenting with plan orders, capacity,
time, failures and repeatable evidence.

## Source of truth and handoff

| Concern | Implementation |
| --- | --- |
| Registry and lifecycle | Stable contract ID and optional Step 04 assignment receipt. Operational views are projected from the existing accepted contract and cargo custody records. |
| Objectives | `ActiveJobObjectives.h` produces a DAG with stable objective IDs, quantity gates, evidence, and one next action. Verified arrival or handover advances the projection. |
| Mission and navigation | `GetJob` exposes the `nextAction` machine type, target node/point and available coordinates. The existing terminal/custody and track actions remain the native command boundary. |
| Plan and insertion | `ActiveJobPlanning.h` evaluates manual, sequential and bounded greedy plans. Native route estimates use the existing Meridian `EstimateRoute` provider. Candidate insertion reads the accepted workloads and current quote, reports estimated deltas where a baseline is feasible, and preserves Step 04 confirmation and validation. |
| Capacity | Each stop starts with actual load, applies proposed pickup, delivery or return, then checks weight and volume. Requiring all active work to fit in the vessel at once would incorrectly reject sequential trips. |
| Deadlines | Takes absolute world time from the freight runtime. Delivery window and projected completion determine slack. Configurable 900 s and 300 s thresholds classify close margins. The game retains custody if the forecast becomes late. |
| Events and recovery | Acceptance, actual handovers, cancellation, rejection and reported damage emit bounded events. The live state and successful custody transitions prevent duplicate progress. |
| Save and migration | The existing economy save stores plan intent, priorities, archived identifiers and bounded events. Old supported freight saves project accepted jobs from their existing records. No counter migration or new stock/ledger writes are needed. |

`GetJobsPage` filters by facility, lifecycle and vessel. It returns a bounded page,
sorted by priority, deadline and ID. `GetJob` includes the objective DAG, actionable
objective IDs, contract history and available job events. `GetActiveJobsSnapshot`
adds plan stops, capacity, schedule warnings and a world-clock revision. Read
operations leave the market, stock and custody unchanged.

Job selections can be handed to the existing Navigation Book. Navigation target
coordinates come from the logistics network. Eligibility and a plan are evaluated
within the game's existing surface transport boundary.

## Implementation decisions and limits

- Job IDs reuse the immutable accepted contract ID. Legacy saves without Step 04
  receipts still get an operational projection. Historical transitions do not
  produce invented events.
- The planner uses actual units held, plus zero or more proposed future actions.
  Dedicated freight gets a no-consolidation rule in the planner. Existing
  contractual loading and handover checks still govern native execution.
- The native default is a chronological plan with priority, a prefix for available
  unload/return steps, and bounded greedy insertion for multiple pending jobs.
  The lab can compare alternative orders. There is no global optimality claim.
- A forecast deadline conflict makes a submitted plan infeasible. A late live job
  stays active and follows the original settlement terms. No pickup deadline is
  fabricated for the current Aster contracts.
- Plans use one currently supported vessel. Reassignment returns a structured
  unavailability or transfer-unsupported reason for another vessel.
- The plan is intentionally not an acceptance prerequisite. When no feasible
  insertion is found, the native preview warns the player. The existing terms
  allow the player to choose a different execution order.
- Risk is recalculated from authoritative world time and saved or generated
  plan intent. High-frequency position and physics changes do not append events.
  Optional NPC, equipment, vehicle fleet and route-loss fixtures do not imply
  those have new native controllers.
- The native archive API retains the original contract and history. The browser
  displays only the jobs present in its imported file.

## Verification

Run the following from the repository root:

```sh
python3 Tools/ActiveJobsLab/lab.py --verify
python3 Tools/ActiveJobsLab/lab.py --benchmark-planning
python3 Tools/ActiveJobsLab/lab.py --benchmark-fixture
python3 Tools/ContractAcceptanceLab/lab.py --verify
node --test Tools/FreightMarketUI/tests/model.test.mjs
```

With a local server for the market, `node Tools/FreightMarketUI/tests/active-jobs-browser.cjs`
tests candidate selection, filters, snapshot import, language switching, and
invalid schema handling. The market browser regression also passes. The Lab
browser test independently verifies capacity repair, partial delivery, evidence
replay, recovery, isolation, and injected route failure.

Portable checks passed for all A–M fixture scenarios and two fixed-seed
1,000-event replays. The objective and planner tests also passed UBSan.
The C++ fixture-to-lab browser checks and job snapshot browser checks ran in Chromium.
The Contract Generator, Economy Lab industry, and Step 04 transaction regressions
passed. The new native audit test covers Aster acceptance, idempotency, cargo
handover, plan revision, cancellation and recovery, and serialized checkpoint
restore. Unreal Engine 5.8.4 and hydrated content are required to run it.
See [native validation](ActiveJobsNativeValidation.md) and
[save ownership](ActiveJobPersistence.md).

## Benchmark results

Portable planning used deterministic synthetic routes and the existing portable
surface-flight formulas. Runtime uses real route estimates from the live network.

| Jobs | Greedy feasible | Distance | Late jobs | Peak load utilization | Mean planning time |
| ---: | :---: | ---: | ---: | ---: | ---: |
| 1 | Yes | 64.03 km | 0 | 23.50% | 0.003 ms |
| 3 | Yes | 703.40 km | 0 | 48.00% | 0.058 ms |
| 5 | Yes | 938.77 km | 0 | 98.00% | 0.219 ms |
| 10 | Yes | 1,739.73 km | 0 | 100.00% | 2.091 ms |
| 20 | Yes | 3,782.27 km | 0 | 100.00% | 14.530 ms |

The benchmark output records empty and loaded distance, cost, end time, capacity
and late-job counts for all strategy/workload combinations. Exact enumeration
found 386.87 km for the three-job distance comparison. The greedy plan found a
feasible schedule with its deadline policy, and bounded local search reduced
its distance to 514.93 km. The archived CSV reports all tested strategies.

The two-job fixture benchmark over 1,000 trials per operation measured means
of 0.759 μs for creation, 2.192 μs for objective projection, 0.625 μs for evidence
processing, 0.884 μs for planning and capacity, 18.794 μs for insertion, 2.565 μs
for a fixture save, and 10.617 μs for fixture restore. Its process peak RSS was
2,064 KiB. At 10,000 retained synthetic contracts the Step 04 acceptance state-copy
benchmark reached 24.042 ms median and 58.013 MiB peak tracked memory. The atomic
publication algorithm was retained.

## Parallel work

Five subagents worked on disjoint paths. The lifecycle/objective agent owned
`ActiveJobObjectives.h` and its test. The planning/capacity agent owned
`ActiveJobPlanning.h` and its benchmark. The persistence agent owned
`ActiveJobSaveData.h` and its documentation. The lab agent owned its tool and
browser tests. The native audit agent owned the acceptance scaling benchmark,
the native audit report and the Unreal automation test. The lead owned runtime,
terminal, and Freight Market integration. Shared contracts were fixed first;
the agents worked independently, and the lead integrated through the frozen
interfaces on the feature branch. There were no Git merge conflicts.
