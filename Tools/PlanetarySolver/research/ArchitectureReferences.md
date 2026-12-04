# Architecture references, versions and licensing

Checked 2026-12-04 against official project repositories/documentation. These projects are design and validation references only; PlanetarySolver does not add them as runtime dependencies and copies no source code from them.

| Project | Recorded version/ref | License observed | Source areas studied | Applied here |
|---|---|---|---|---|
| [VPLanet](https://github.com/VirtualPlanetaryLaboratory/vplanet) | release v2.5.36, commit `996173d` | MIT | repository `src/`, DistRot/POISE documentation, module coupling and release validation layout | explicit module contracts, shared authoritative state, physical assumptions beside outputs |
| [Basilisk](https://github.com/AVSLab/basilisk) | release v2.12.2, commit `dad700e` | ISC | simulation/task lifecycle, message-oriented module boundaries, attitude/reference-frame documentation | deterministic priority/task ordering, separate clock, analytic attitude, explicit quaternion convention |
| [ClimaCoupler.jl](https://github.com/CliMA/ClimaCoupler.jl) | release notes through v0.3.0; repository `main` inspected as current line | Apache-2.0 plus NOTICE | component-independent coupler, independent component time steps, flux accumulation/checkpoint behavior | independent module intervals, snapshot of scheduler state, exchange fields owned by one module |
| [PROTEUS](https://github.com/FormingWorlds/PROTEUS) | `main`; no release tag asserted, Zenodo concept DOI `10.5281/zenodo.21358380` | Apache-2.0 | `proteus.py` central orchestration, shared `hf_row`, wrapper/backend/common separation, named physics stages | small central coordinator, replaceable boundary providers, physics modules isolated from adapters |
| [NASA NAIF SPICE](https://naif.jpl.nasa.gov/naif/toolkit.html) | N0067, released 2022-01-03 | NAIF rules, not an ordinary OSI license | `pxform`/`sxform`, body-fixed/inertial frames, derivative block and time semantics | position and state transforms are separate; velocity includes `ω×r`; time scale/epoch are explicit |

## License conclusion

MIT, ISC and Apache-2.0 permit broad reuse subject to their notices, but this implementation only adopts architecture ideas and mathematical conventions. No third-party source or notice is vendored. SPICE redistribution has special NAIF rules: an unmodified toolkit may not simply be mirrored without written clearance, although SPICE modules may be included in a customer-built SPICE-based package under those rules. PlanetarySolver therefore keeps SPICE as an external validation reference and does not redistribute CSPICE.

The STAR-PROJECT repository did not expose a project license in the material available during this run. That must be resolved by the repository owner before redistributing this solver or incorporating copied third-party code. The current change avoids that question by remaining original code with citations.

## Architectural decisions and non-decisions

- Module registration is intentionally smaller than VPLanet/Basilisk: each module declares `requires`, `produces`, `owns`, `intervalS`, `priority` and `update`.
- The scheduler is deterministic and multirate, but not a general event graph, distributed coupler or adaptive integrator.
- Flux accumulation across unequal component steps is not yet generalized. The demo holds the most recent illumination across a thermal interval; convergence must be checked when intervals change.
- The state store is authoritative and serializable. Functions and live engine objects are forbidden from snapshots.
- The fixed-star provider is an explicit boundary. A future orbital provider can replace it without changing illumination or thermal modules.
- No external runtime dependency was introduced.

## Source review limitation

Official release pages, architecture pages, license files and selected source/documentation paths were inspected. The connected GitHub research tool reached its account usage limit while querying exact latest commits, so this record does not claim a complete line-by-line audit of every external repository. Version claims above are restricted to official pages actually returned; PROTEUS deliberately records `main` rather than inventing a tag.
