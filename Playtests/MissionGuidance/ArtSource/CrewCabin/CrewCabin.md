# Meridian survey launch

The pressure hull, crew fittings and landing gear use metres in Blender. Positive X points toward the nose, positive Y to port and positive Z upward. To convert a position to Unreal centimetres, multiply by 100 and reverse Y.

| Assembly | Unreal pivot in cm | Movement |
|---|---|---|
| CrewFuselage and CrewInterior | 0, 0, 0 | Hull and fixed fittings |
| CrewStick | 448, 0, 83 | Tilts with pitch and roll input |
| CrewThrottle | 455, −47.8, 82.3 | Rotates with main thrust |
| CrewLiftLever | 455, −57, 82.3 | Rotates with lift thrust |
| CrewPedalL | 492, −25.7, 40.5 | Pivots with left rudder input |
| CrewPedalR | 492, 25.7, 40.5 | Pivots with right rudder input |
| CrewHatch | 41, 125, −29 | Opens 105° about local positive Z |
| CrewHandle | 116, 131, 75 | Turns −62° about local Y before the door moves |
| CrewStairHead | 87.5, 121.8, −29.8 | Folds into the side bay |
| CrewStairFoot | 87.5, 292, −107.5 | Folds against the upper flight |
| Aft legs | −461, ±108, −44 | Telescope and fold towards the keel |
| Forward legs | 103, ±88, −44 | Telescope and fold towards the keel |

The open entrance is 905 mm wide and 1,955 mm high. The seven treads are 940 mm wide and 365 mm deep. From the upper platform the boarding route passes through the vestibule and turns forward along the starboard aisle to the seat.

The airframe sections, wing stations and mechanism datums are in [Geometry.json](../SurveyCraft/Geometry.json). The [five-sheet engineering drawing](../SurveyCraft/Meridian-Survey-Launch.pdf) gives the plan, sections, cockpit and boarding layout. The [quarter view](../ReferencePlates/Ship/owner-quarter.png) supplies the exterior proportions.

Run `ArtSource/SurveyCraft/TraceAirframe.py` and `DrawBlueprint.py` with Python, then `BakeLivery.py` and `BakeDeck.py` for the exterior and cockpit finishes. Run `BuildCabin.py` through Blender to build the assembled model, FBX meshes, collision solids and clearance record. `Components.json` lists pivots, materials and triangle counts. `Clearance.json` records the door and handle sweeps, the dimensions of the hatch opening, the walking envelope and handrail heights. Run `Tools/ImportSurveyCrew.py cabin` in the Unreal Editor Python environment to install the assemblies and materials.

The seated eye is 3.98 m forward of the hull datum and 1.39 m above it. The three flight displays surround the central keypad in an opaque rack. The inboard heel pans, twin throttle tracks and central stick have separate pivots. Hold the right mouse button to look around the flight deck and left-click a screen bezel or keypad key while looking at it.
