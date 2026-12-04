# Rotation-environment validation results

Run on 2026-12-04 with Node v24.22.3, Darwin 24.6.0 arm64.

| Check | Result | Acceptance |
|---|---:|---:|
| Existing 0.1.0 regressions | 10/10 pass | no failure |
| New rotation/environment tests | 8/8 pass | no failure |
| One-period quaternion closure | 0 | < 1e-12 norm |
| Body/inertial round trip | 1.2561e-15 m | < 1e-12 m |
| Numerical sphere intercepted power | 1.4721e-8 relative error | < 2e-5 |
| Four-planet publications | 24 per planet per rotation | exactly 24 |
| Demo scheduler updates | 1,506–3,456 per planet | deterministic count |
| Repeated demo output | byte-identical; SHA-256 `76e61c41ca10b5e667a765aeae932e215b180ab59785c3aaf13fbc0cf6724be8` | exact match |

The legacy validation also reproduced the standard-atmosphere pressure errors (−0.0599 Pa at 11 km and −0.0126 Pa at 20 km), fourth-order thermal timestep convergence and conservative zonal energy ledger. Wall-clock timings are kept out of the generated physical result so repeated demo runs are byte-identical.

The four-planet temperatures are not validation against game canon. They use the explicitly experimental 900 W/m² stellar boundary, albedo 0.3 and provisional two-layer heat capacities in `demo/four-planets.json`.

## Reproduction

```text
node --test
node validation/run.mjs
node validation/rotation-environment.mjs
node demo/four-planets.mjs --write
```
