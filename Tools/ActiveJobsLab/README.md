# Active Jobs Lab

From the repository root, run the lab with Python 3 and a GNU-compatible C++17 compiler.

```sh
python3 Tools/ActiveJobsLab/lab.py
```

Open [the local lab](http://127.0.0.1:8771). It compiles into a temporary directory, listens on localhost, and starts with a fresh fixture. Set `CXX` to an alternate compiler executable or pass `--port` to change the listening port. The lab works offline.

The lab calls the same C++ objective projection, deadline checks, and planner used by the game. A deterministic fixture supplies accepted assignments, route estimates, custody evidence, and save data. The browser sends intent to the fixture and displays the computed results. A fixture snapshot is stored in this browser and cannot load an Unreal SaveGame.

## Inspect the fixtures

| Scenario | What to inspect |
|---|---|
| A · Single contract | Simulate pickup, arrival at North Ridge Mine, delivery, then inspection. The final state is ready for settlement. |
| B · Shared origin | Two pickups at Aster Transfer share a departure stop. Compare the projected load before and after each delivery. |
| C · Return freight | The second job picks up at North Ridge Mine and brings a load back to Aster Transfer. |
| D · Capacity conflict | The initial draft overloads one leg. Optimize the draft to deliver one job before collecting the other. The actual hold stays empty. |
| E · Sequential feasibility | The valid stop sequence starts with a pickup and delivery. Move the second pickup earlier to expose the capacity conflict. |
| F · Deadline conflict | The second delivery misses its deadline. Compare the projected arrival, deadline, and slack. |
| G · Dedicated shipment | The draft attempts to mix dedicated and other cargo. Reorder the stops and inspect the constraint. |
| H · Partial delivery | Pick up two units, arrive at North Ridge Mine, and deliver one. The second remains aboard and two units are still waiting at the origin. |
| I · Cancellation | Cancel before pickup, or start again, collect two units, and cancel. The second case requires returning real cargo before closing. |
| J · Route failure | The scenario opens with an unavailable route. Attempt arrival, restore the route, and try again. |
| K · Save and restore | Save before pickup and while carrying cargo. Restore a saved fixture after a later action. |
| L · Duplicate evidence | Complete a pickup or delivery and replay the same evidence. The cargo counts and event sequence stay unchanged. |
| M · Market isolation | Revise the market quote and compare the market version in the status bar with the accepted quote in the job registry. |

**Evaluate candidate** estimates how an additional fixture assignment would fit. **Import accepted assignment fixture** explicitly adds one accepted fixture to the registry so it can be handled in the lab. These controls do not request acceptance from the game.

## Verify

```sh
python3 Tools/ActiveJobsLab/lab.py --verify
python3 Tools/ActiveJobsLab/lab.py --benchmark-planning
python3 Tools/ActiveJobsLab/lab.py --benchmark-fixture
```

The runner tests the shared portable headers and fixture scenarios. It verifies that plan queries do not mutate inventory or cargo state, that custody evidence cannot be applied twice, and that snapshots round-trip in several lifecycle stages. A seeded 1,000-event fixture replay checks invariants and compares the resulting snapshot across two runs. The benchmarks report synthetic in-process results. The fixture benchmark reports averages for seven operations across 1,000 trials each and process peak resident memory when available on Linux. The plan timing includes the capacity profile.

The optional browser smoke test uses Node.js, Playwright, Chromium, and a running lab.

```sh
node Tools/ActiveJobsLab/tests/browser.cjs
```

Set `PLAYWRIGHT_MODULE`, `CHROMIUM_BIN`, or `ACTIVE_JOBS_LAB_URL` to override the default tools or address. Pass a PNG destination as the first argument to capture the optimized capacity-conflict fixture. The test checks the plan repair, cargo state, duplicate evidence, save and restore, market isolation, and route failure.
