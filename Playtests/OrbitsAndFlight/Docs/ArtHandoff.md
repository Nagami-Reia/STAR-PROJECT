# Survey routes and model sockets

Model in metres. The game uses centimetres, with local +X forward and +Z up. Planetary props are attached to the local surface frame. The ship and station are moving reference frames. The camera views below come from a Windows playthrough that filed all four records and returned the pilot to Meridian.

## Ship and cockpit

| Part | Dimensions or position in the ship frame |
| --- | --- |
| Main hull | 6.20 × 2.40 × 1.00 m, centred on the ship origin |
| Wing box | 2.20 m long and 5.50 m across, centred at (−0.55, 0, −0.25) m |
| Raised cockpit shell | 1.90 × 1.55 × 0.65 m, centred at (0.75, 0, 0.70) m |
| Gear centres | X −1.45 and +1.65 m, Y ±0.86 m, Z −1.30 m |
| Gear feet | Z −2.20 m relative to the origin |
| Pilot camera | Ship origin. Give the pilot a separate interior mesh with a forward view of the berth and a downward view of the landing reference. |
| Boarding and exit | The surveyor boards within 8.50 m. The normal exit checks positions 5.20 m from the ship. |

The player sees the hull at walking height, then uses the cockpit throughout interplanetary flight. Preserve the sightline to the alignment marks on the station face. The surveyed landing ring on Ferrum has a 60 m outer diameter and an unobstructed central diameter of at least 16 m. [Parked ship](ArtHandoff/Ship-on-pad.png) · [Ferrum from 600 m](ArtHandoff/Redbank-approach.png) · [Berth on approach](ArtHandoff/Station-approach.png)

At Coldstep the ship stays level while the pilot looks down 82.0°, 62.4° and 40.2° during descent. A horizontal panel 0.75 m below the eye intersects these views at 0.11, 0.39 and 0.89 m forward. Keep enough lower glazing or open floor around those points to see the instrument's ground reference. [600 m view](ArtHandoff/coldstep-600m.png) · [126 m view](ArtHandoff/coldstep-125m.png) · [58 m view](ArtHandoff/coldstep-60m.png)

Run `Tools/CheckCockpitSightlines.py` in Blender on the exported cockpit. It checks the descent views, forward coupling and the port and starboard entry lights from the 88 m rendezvous. Supply `--clear-material` for each glazing slot that transmits the view in Unreal. Review the frames and reflections from the same camera positions in the packaged game.

## Meridian Express

The moving vehicle origin follows the rail in its local +X direction. The underframe spans 21.0 × 3.6 m. The passenger deck spans 17.0 × 3.1 m and its centre is 1.22 m above the rail origin. The roof is 20.0 × 3.7 m, centred at Z 4.10 m. The passenger camera is at (2.60, 0, 3.04) m. The traction sound comes from (−3.10, 0, 0.70) m.

Keep the platform, rails and direction of travel visible from the seated camera. The posts lie at X −7.50, −2.50, 2.50 and 7.50 m, Y ±1.43 m. The station exit stands 5.20 m across the track from the rail centre. The spaceport and city stops lie at eastings 74 m and 15,000 m. [Platform approach](ArtHandoff/Train-platform.png) · [Passenger view](ArtHandoff/Train-interior.png)

## Field offices, mining districts and rocks

The Redbank, Coldstep and Ashgate pad origins use east and north in metres. Each apron is 29 × 26 m. A 6.5 m paved route opens into a public square 21 m across. The office floor spans 15 × 16 m around (65, 0). Its transaction point is at (64, 0, 1.8) m. The long counter stands at X 66.6 m. Keep the entry facing the approach from the pad, and preserve the aisle between the transaction point and the route back outside. The walking eye is 1.75 m above the collision floor. [Square and office sightline](ArtHandoff/Redbank-square.png)

| Exposure | What the player must be able to see and reach |
| --- | --- |
| Meridian columnar basalt | The visible joint network matches the core cross-section in the report. A camera trace reaches 5 m, within 22 m of the Quarry 04 counter. Keep the observed face on the outcrop actor and preserve its collision. [Sampling view](ArtHandoff/Quarry-core-face.png) |
| Ferrum iron cuts | The west and east faces are centred at eastings 152 m and 173 m. Each exposure spans 9.6 m. Their ore bands are 0.42 m and 1.37 m thick. Keep both bands traceable from the mine road. The sampled records in the complete atlas contain 32.4% and 58.7% iron. [East bench face](ArtHandoff/Iron-east-face.png) |
| Rime shelf margin | The exposed contact extends from X 148 m to 180 m. Pale ice forms a raised lip above dark bedrock. The player needs two distinct fixes at least 8 m apart, made while looking at the contact. [First field fix](ArtHandoff/Ice-contact.png) |
| Cinder lava overlap | The older, smoother flow continues visibly underneath the younger, rougher sheet at its exposed edge. Preserve the face the player points at and a view of both surface textures from the same position. [Overlap from the player's eye](ArtHandoff/Lava-overlap.png) |

The three off-world investigations trace up to 5.20 m from the eye. Preserve the identity of the sampled collision components under any new visual mesh. Keep the Redbank east pedestrian opening through the gravel rim, and both the open mine road and the sheltered gallery at the dust crossing.

Place the [field cameras](../ArtSource/FieldReferences/FieldCameras.json) in the district scene using the [Blender camera script](../Tools/FieldReferenceCameras.py). They use the same pad origin as the exposure meshes. Each view includes the surveyor's eye, forward and up vectors, and the surface point under the reticle. At Ferrum the west and east sampling views are 3.05 m and 3.06 m from their respective iron cuts. At Rime, look for the basal junction beneath both sampling views. At Cinder, the surveyor sights the face above the basal line and can see the older flow continuing beneath it.

The three [playable exposure meshes](../ArtSource/FieldReferences) use the district pad as their origin. In Blender's OBJ importer select Y forward and Z up. East is +X, north is −Y and all three axes are in metres. The seven named components retain the slope beneath each bench and shelf. The accompanying [coordinates](../ArtSource/FieldReferences/FieldReferences.json) include seven vertices along each edge of each iron-rich band and 17 along each junction and upper lip on Rime and Cinder. The two filed ice fixes and the filed lava overlap align with the exported contacts. [Runtime export](../Tools/ExportFieldReference.py) · [Blender readback](../Build/Evidence/ArtCoordinates/FieldFrames/BlenderReadback.json) · [Filed coordinates](../Build/Evidence/ArtCoordinates/FieldFrames/FiledFixReadback.json)

The 18 cm Quarry 04 specimen crosses three columns. Its centre in the Blender source is X +0.311887 m, Y +0.094274 m. The report uses the joints at Z −0.035 m. The source and the printed joint pattern agree within 0.45 mm across the specimen, sampled every 0.25 mm in both directions. Keep this section when weathering the sides above it. [Registration and column indices](../Build/Evidence/ArtCoordinates/quarry-source-section.json)

From the checkout, run `python Tools/CheckQuarrySection.py --obj path/to/QuarryBasalt.obj` on the exported mesh. The check compares the physical cross-section with the drawing used by the report. It prints the intersected columns and the physical-to-printed and printed-to-physical distances in metres. [Section checker](../Tools/CheckQuarrySection.py)

## Orbital berth, lock and archive

The station model origin is the coupling point. The ship approaches in +X. Its nominal handover is at (−88, 1.6, 0.65) m in the moving berth frame. The 0.40 m rails are centred at Y ±5.5 m, leaving about 10.6 m between their inner edges. The pilot couples within 2 m, inside 0.70 m lateral offset, at up to 0.65 m/s relative speed and 7° heading error. Keep the axis and the first pair of physical guides visible at 88 m and during final alignment. [Coupled cockpit](ArtHandoff/Station-coupled.png)

The moving hatches stand at X 4.45 m and 9.60 m. Each door panel measures 0.16 × 2.05 × 2.78 m. The lock control is centred at (8.63, 1.99) m in plan. The player waits 4.5 s for the pressure transition, walks down the corridor and turns right at X 20.60 m. The archive interaction radius is 1.75 m around (20.60, 10.20) m. Preserve the view of the next turn from the preceding doorway and leave enough room to walk the same route back to the ship. [Operating the lock](ArtHandoff/Station-airlock.png) · [Archive turn](ArtHandoff/Archive-turn.png)

## Asset delivery

The six original landform FBXs were opened in Blender 5.2.3 and their imported static meshes measured in Unreal 5.8.4. For a vertex at `(x, y, z)` metres in the Blender file, the project importer places it at `(100x, −100y, 100z)` centimetres in Unreal. Across the six local bounding boxes the maximum discrepancy was below 0.00001 cm. Model a ship nose along Blender +X and a starboard step on Blender −Y. [Blender bounds](../Build/Evidence/ArtCoordinates/blender-bounds.json) · [Unreal bounds](../Build/Evidence/ArtCoordinates/unreal-bounds.json)

Keep the editable Blender source or generator for each family, named material slots, UVs, explicit pivots and collision geometry. The existing landform FBX path creates Unreal static meshes under the survey content directory, assigns their materials and generates three levels of detail. The existing Quarry 04 mesh uses a triangulated local-metre OBJ with a Y-axis reflection on import. Use the relevant path for each family and preserve the matching specimen geometry. [FBX import and LOD settings](../Tools/CreateGeologyAssets.py) · [Quarry mesh loader](../Source/StarProject/QuarryBasaltOutcrop.cpp)

The [Blender inspector](../Tools/InspectBlenderExports.py) reports UV coverage, material use, pivots and collision hulls. The [Unreal inspector](../Tools/InspectUnrealMesh.py) reads material bindings and render buffers at each LOD in the full editor. An import check using a copy of the original basalt block retained two material sections and two render UV channels at 5,346, 1,604 and 348 triangles. A simple ray hit the top of its offset convex hull at 24.00 cm and missed on either side. Opening the saved asset in a second editor process reproduced the result. [FBX measurements](../Build/Evidence/ArtCoordinates/fbx-import-probe.json) · [Saved Unreal asset](../Build/Evidence/ArtCoordinates/unreal-import-probe-reopened.json)

For a new family, measure the exported FBXs with Blender and pass the resulting JSON to the [family importer](../Tools/ImportSurveyMeshes.py). Its manifest takes the export directory in `root`, the Blender JSON path in `measurements`, the Unreal content folder in `destination`, and two mappings. In `materials`, map each used FBX slot name to the Unreal material asset. In `meshes`, map each relative FBX path to `authored` for explicit collision shapes or `none` for a visual mesh. File paths in the manifest resolve from its directory. Run the full editor with `-ExecutePythonScript="Tools/ImportSurveyMeshes.py Family.json Receipt.json"`, passing absolute forward-slash paths for the script and its two arguments on Windows. Each mesh keeps its FBX filename on import and reimport.
