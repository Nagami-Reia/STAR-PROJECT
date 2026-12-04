# Rotation/illumination microbenchmark

Command: `node benchmarks/rotation.mjs`

2026-12-04 sample on Node v24.22.3, Darwin 24.6.0 arm64:

- 200,000 analytic rotation plus local-illumination evaluations
- 725.90 ms elapsed
- 275,522 evaluations/s

This is a single-process JavaScript microbenchmark after process startup. It is not a UE frame-time claim, does not include JSON publication or weather-grid work, and must be repeated on the target Windows/UE hardware. Module timing in the four-planet demo peaked at 0.348 ms in this run; those timings include JavaScript scheduler and state cloning overhead and are diagnostic only.
