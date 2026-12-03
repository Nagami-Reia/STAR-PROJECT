# Field geology materials

Distances use metres. The generated geological plate supplies the 45 cm mineral patterns for Meridian basalt, Ferrum ironstone, Rime ice and Cinder lava. Each finish combines those patterns with photographic texture data. The four location plates give the surrounding landform and the colour relationship between the exposure and its host rock. [Field plate](../ReferencePlates/Worlds/field-geology-atlas.png)

| Source surface | Artist | Measured square width | Use |
| --- | --- | ---: | --- |
| [Sandy Gravel](https://polyhaven.com/a/sandy_gravel) | Charlotte Baglioni | 2.10 m | Meridian sediment |
| [Dry Ground Rocks](https://polyhaven.com/a/dry_ground_rocks) | Rob Tuytel | 4.00 m | Ferrum mine spoil |
| [Snow 02](https://polyhaven.com/a/snow_02) | Rob Tuytel | 2.00 m | Rime firn and ice microrelief |
| [Dark Rock 02](https://polyhaven.com/a/dark_rock_02) | Amal Kumar | 2.00 m | Cinder country rock and scattered rock faces |
| [Tiger Rock](https://polyhaven.com/a/tiger_rock) | Dario Barresi | 2.55 m | Ironstone mineral grain |
| [Volcanic Rock Tiles](https://polyhaven.com/a/volcanic_rock_tiles) | Charlotte Baglioni | 1.80 m | Stone interiors sampled for basalt and lava microrelief |

The three photographic maps in each set are diffuse colour, DirectX tangent-space normal, and packed ambient occlusion, roughness and metallic. The red, green and blue mask channels carry those three quantities in that order. Only the colour maps use sRGB. The field masks retain photographed occlusion and mineral response. Their roughness includes local grain and cavity variation from the matching scan. Each original source file has a download URL and MD5 in the [source manifest](Sources.json). Poly Haven distributes the assets under [CC0](https://polyhaven.com/license).

The seven district exposure meshes have one UV repeat per 0.48 m. Quarry 04 uses 0.60 m per repeat and a separate baked occlusion atlas on UV1. The material instances convert those coordinates to the 0.45 m mineral scale. The saw cut has directional tool marks and smoother reflectance. Exposed joint faces, weathered caps and loose talus have separate surface responses. The flanks of a lava rope are glassier than the oxidised earlier flow. Clear compacted ice has less roughness than bubbly firn.

On natural terrain, three-dimensional projection follows the surface in metres. The deposits transition into regional colours with increasing projected pixel size. The local and orbital materials share the same spherical map of mineral reflectance. Meridian has pale sediment basins against basalt uplands. Ferrum has folded iron-bearing belts, Rime has a fractured firn margin, and Cinder has overlapping lava sheets with weathered fronts. Each map carries eight pixels of longitude overlap and polar padding. Small rocks use projection centred on each placed mesh.

## Rebuild

1. Run `python Tools/AcquireGeologyScans.py` to fetch and verify the photographic maps.
2. Run `python Tools/BuildGeologicalSurfaces.py` to rebuild the four face texture sets and the four calibrated field masks.
3. Run `python Tools/BakeGeologicalProvinces.py` to bake the spherical province maps and the local sediment-depth field.
4. Build the quarry apron, natural shoulders, glacier fronts and lava clasts in Blender with [BuildLandforms.py](../GeologyForms/BuildLandforms.py). The input district scene and the quarry survey retain their local metre frames.
5. Execute `Tools/ImportGeologyScans.py` and then [ImportLandforms.py](../../Tools/ImportLandforms.py) in Unreal Editor to install the geological materials and field meshes.

In [Finishes.json](Finishes.json), each terrain entry gives the world, source deposit, face texture family, face width, mean linear luminance of each layer and normal strength. Each exposure entry gives the face family, model UV repeat width, linear pigment multiplier, normal strength, roughness adjustment, saw-cut weight, weathering and baked-atlas use.
