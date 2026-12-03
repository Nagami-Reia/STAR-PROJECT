# Quarry 04 basalt exposure

`QuarryBasalt.blend` is the editable outcrop. The FBX uses the outcrop actor origin, with a 6.65 × 3.89 × 2.65 m bounding box. The sampling surface uses the companion triangulated OBJ at the same origin. The lamp is a separate fixture on the actor. The core bench is 1.10 m above the origin, with the centre of the 18 cm specimen at Blender (0.311887, 0.094274) m in plan.

| FBX slot | Surface | Roughness | Specular | Normal map and strength |
| --- | --- | ---: | ---: | --- |
| Basalt_Weathered | Exposed column walls | 0.86 | 0.40 | Rock · 0.60 |
| Basalt_Cap | Weathered column tops | 0.92 | 0.35 | Rock · 0.80 |
| Basalt_Fracture | Broken joint faces | 0.58 | 0.50 | Rock · 0.35 |
| Basalt_Sawn | West saw cut and core bench | 0.40 | 0.50 | Sawn · 0.50 |
| Basalt_Talus | Fallen fragments | 0.88 | 0.38 | Rock · 0.90 |

The `Weathering` colour attribute is stored as sRGB in the FBX. Decode it to linear before multiplying by the `QuarryBasalt_AO` atlas. The atlas uses `UVAtlas` on channel 1. The OpenGL normal maps use `UVDetail` on channel 0 with one repeat per 0.60 m. Unreal flips the green channel at texture import. The exact finish values, section geometry and socket coordinates are in [the build report](QuarryBasalt_BuildReport.json).

## Rebuild

Run Blender in background mode with [BuildModels.py](BuildModels.py). The generator writes the scene, exports, maps and section readback into this directory. Verify the generated OBJ against the live report with [CheckQuarrySection.py](../../Tools/CheckQuarrySection.py), then copy it to `Content/SurveyData/QuarryBasalt.obj` for survey traces and walking collision. Refresh `BlenderMeasurements.json` with [InspectBlenderExports.py](../../Tools/InspectBlenderExports.py) using the FBX as its input.

Run the full Unreal Editor with `-ExecutePythonScript="…/Tools/ImportQuarryArt.py …/import-receipt.json"`. Supply absolute forward-slash paths on Windows. The importer builds the five materials and the three render LODs under `/Game/Survey/Geology/Quarry04`.
