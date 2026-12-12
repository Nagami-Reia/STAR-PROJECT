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
the flight comparisons use the time-based quote. This lab covers the Aster
slice. It does not simulate a larger freight market or model physical damage.

Run `node Tools/EconomyLab/test-model.mjs` with a C++17 compiler available as
`c++`, or set `CXX` to a GCC- or Clang-compatible compiler. It builds the
portable C++ model used by the game and compares quote and settlement outputs
with the browser model for the same scenarios.
