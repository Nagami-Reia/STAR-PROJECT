# Economy Lab

Serve the repository locally with `python3 -m http.server 8000` and open
[the Economy Lab](http://localhost:8000/Tools/EconomyLab/). No external services
are required. The lab loads `Config/LogisticsEconomy.json` and lets you edit,
preview, and export the same file format. Use the configuration picker to open
a different version.

The route field defaults to the approximate catalog route in
[Meridian Freight](../../Docs/MeridianFreight.md). To calibrate against actual
play, use **Export delivery telemetry** on the in-game settlement panel.
Import the resulting files from `Saved/Logistics/`. The comparison applies the
loaded configuration to recorded flight time, distance, and jump counts.
Export the comparison as CSV to review repeated flights. Use recordings of
the same contract and shipment when comparing changes to pricing parameters.

The alternative weight-based quote appears as a reference only. The game and
the flight comparisons use the time-based quote. Flight repricing accepts recorded contract terms beyond the Aster
slice. Damage effects in the simulator come from its explicit risk assumptions.

Run `node Tools/EconomyLab/test-model.mjs` with a C++17 compiler available as
`c++`, or set `CXX` to a GCC- or Clang-compatible compiler. It builds the
portable C++ model used by the game and compares quote and settlement outputs
with the browser model for the same scenarios.

## Monte Carlo experiments

Choose a seed and at least 10,000 generated offers per strategy. Compare seven
strategies in the same experiment, inspect the profit and career charts, and
export contract rows to CSV or all results and balance histories to JSON.
Attempts are chosen from the offer pool. An unselected offer is included in
the generated count only. Insolvency is the fraction of 20 independent careers
that went negative or ran out of capital for a pickup.

Run `node Tools/EconomyLab/test-simulation.mjs --report` to reproduce the
baseline summary. This is a scenario simulator with synthetic routes.
Its economics, cargo catalog, capacities, delays and policy inputs come from
the shared config. The results describe those assumptions, while imported
flight records measure actual gameplay.
