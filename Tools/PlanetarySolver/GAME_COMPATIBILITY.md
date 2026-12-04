# STAR-PROJECT compatibility matrix

Repository baseline: `main` at `29a7c39dcb52749e692fdd3db932edd2d1f59402`. PR #17 head `505aa55` is already in main and was three commits behind it when checked. No game source was modified.

| Existing subsystem / evidence | Existing owner and data | Solver v0.2 output | Frame / units | Suggested cadence | Integration status and limitation |
|---|---|---|---|---|---|
| Root `SurveyAtmosphereModel` | Owns canonical radius, density, atmosphere mass/composition, reference temperature and `RotationHours`; already uses `4π/P sin(latitude)` in its wind closure | `periodS`, `angularVelocity`, optional Coriolis helper | Body-fixed, SI | configuration load; dynamics on demand | Compatible. Do not replace its atmosphere profile or wind closure. Use one canonical source for period to avoid drift. |
| PR #13 four persistent weather grids | Owns grid state, transport, inventory, checkpoint and local weather observations; already computes body-fixed solar geometry | orientation, star direction in body frame, local normal flux, local solar time; common clock/snapshot envelope | Body-fixed grid, SI | illumination 1–5 min model time; thermal/weather keeps its own stable step | Contract only. No competing weather grid implemented. Binary branch integration and Windows replay remain open. |
| PR #14 Phase II climate | Owns phase change, moving-terminator ledgers, layered transport, observatory data and experimental synthetic orbit geometry | replace synthetic spin/terminator boundary when selected; versioned provenance distinguishes experimental/canonical | Existing grid coordinates, SI | its coupler cadence | Must choose exactly one celestial-geometry owner. Solver does not import Phase II climate code. |
| PR #10 `UAtmosphereVisualComponent` | Owns clouds, haze, shadow quality and visual presets; consumes weather state and deliberately adds no clock/save schema | illumination direction, day/night, optional physical flux only | UE world/body vectors; renderer-specific values remain UE-owned | visual publication at 1–10 Hz, independent of physics step | Compatible adapter target. Solver never writes cloud material, Mie scale or rendering quality. Off-origin/rotating-planet visual test is still required. |
| PR #15 `Playtests/OrbitsAndFlight` | Independent UE 5.8.4 project with its own ephemeris, body rotation, weather copy and local flight frames | v0.2 body orientation and body/inertial state transform can be compared to `SurveyEphemeris::BodyRotation` / `SurveyOrbitalFrame` | Game code multiplies metres by 100 for UE centimetres; `FVector`/`FQuat` mapping must be declared | flight frame per physics tick; environment slower | Do not overwrite its orbital motion or synchronous-spin catalogue. Reconcile its canonical period choice before enabling an adapter. |
| Root/Mission Guidance clock and saves | Existing environment/weather clocks and checkpoint generations own gameplay persistence | solver clock metadata and v0.2 snapshot for solver-owned fields | MODEL seconds plus explicit epoch ID | checkpoint only | Embed as a versioned child record; do not change game save schema without migration tests. |
| Local solar-time HUD (`SurveyGuidance`) | Calculates UI solar time from source-star direction and surface up vector | localSolarTimeHours and star direction are available for parity checks | local surface / UE | display rate | Keep HUD formatting in game. Compare values before replacing its calculation. |
| PR #16 System Atlas HTML | Read-only ephemeris interface, SI data, offline file, experimental/canonical distinction | JSON v0.2 environment envelope and four-planet demo | system inertial/body-fixed, SI | Atlas playback cadence | Compatible without UI redesign. Browser adapter must reject unknown schema versions and preserve provisional labels. |

## Coordinate contract required before UE hookup

The repository demonstrates SI-to-UE conversion with `CentreM * 100`, north/east-positive surface input, `FVector` and `FQuat`, but no single reviewed document fixes every solver-to-UE axis and quaternion-order convention across root, Mission Guidance and OrbitsAndFlight. Therefore v0.2 deliberately refuses to provide a hidden default mapping. The adapter call must state:

1. solver axes expressed in UE X/Y/Z rows;
2. target handedness;
3. 100 target units per metre;
4. whether the UE quaternion is constructed from a verified matrix or explicitly reordered;
5. origin/large-world tile policy and the centre velocity used for state transforms.

## PR findings

- #10 is visual-only and weather-ready; it must consume rather than own the physical clock.
- #13/#14 already constitute the weather/climate implementation. v0.2 supplies boundaries and contracts, not a replacement model.
- #15 is a separate large LFS UE project and has an independent physical catalogue; native integration cannot be claimed from Node tests.
- #16 is the HTML consumer and keeps orbital data read-only/provisional.
- #17 supplied the preserved 0.1.0 numerical library on which this work builds.
