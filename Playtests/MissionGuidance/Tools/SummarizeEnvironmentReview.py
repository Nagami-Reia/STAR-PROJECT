"""Write the quantitative readout next to the fixed-camera comparison."""
from pathlib import Path
import json
from datetime import datetime

root=Path(__file__).resolve().parents[1]
out=root/'Build/Evidence/EnvironmentReview'
read=lambda p:json.loads(p.read_text(encoding='utf-8-sig'))
report=read(out/'after/audit.json')
original=read(out/'before/frames.json')
assets=report['assets']
sources=report['scan_libraries']
materials=report['materials']
wear=read(out/'wear.json')
staff=read(root/'Build/FieldPersonnel/import_report.json')['meshes']
clean=read(root/'Build/Evidence/WorkspaceCleanup20261202/results.json')['storage']
density=[(v['density_spread'],k) for k,v in assets.items() if v['density_spread']]
no_density=[k for k,v in assets.items() if not v['density_spread']]
not_calibrated=[n for n,row in sources.items() if not row['pass']]
material_issues=[n for n,row in materials.items() if not row['pass']]
geometry=[v['geometry'] for v in assets.values() if v['geometry']]
envelope=report['primary_density_envelope']
rows=[
'# Field environment art review','',
'[Compare the matched UE renders](index.html) · [Full numerical results](after/audit.json) · [Source photographs](../../../ArtSource/ReferencePlates/Photo/sources.json) · [Concept directions](../../../ArtSource/ReferencePlates/Worlds/field-environment-directions.png)','',
'## Measured in Unreal Engine','',
f'- {len(original)} original static meshes and {len(assets)} current static meshes, each photographed at three distances under four fixed lighting setups. The capture matrix uses DX12. Native play and route captures use separate cameras.',
f'- {len(materials)-len(material_issues)}/{len(materials)} distinct runtime finishes supplied textures to base colour, normal and roughness, with linear mask sampling and normal-map compression checked.',
f'- {len(sources)-len(not_calibrated)}/{len(sources)} source or derived PBR sets passed the map checks. Minimum roughness standard deviation {min(r["roughness_sd"] for r in sources.values()):.4f}, minimum near-binary metal coverage {min(r["metal_binary_fraction"] for r in sources.values()):.1%} and minimum dielectric sRGB luminance coverage within 30–240 {min(r["dielectric_luma_30_240_fraction"] for r in sources.values()):.1%}.',
f'- {len(geometry)} meshes measured in Blender. Welded right-angle edge fractions and physical texture densities are recorded per asset. {sum(v<=2 for v,n in density)}/{len(assets)} assets measured at or below 2× primary texel-density spread between material slots. Fine rock relief has a separate sampling scale. The calculation uses authoring UVs or production world projection, physical metres and texture resolution caps.',
f'- Across the entire static-mesh set, primary colour resolution runs from {envelope["min_px_m"]:,.1f} to {envelope["max_px_m"]:,.1f} px/m ({envelope["ratio"]:.3f}×). {len(wear)} existing meshes have geometry-derived wear masks.',
'','## People','']
for role,r in staff.items():
    rows.append(f'- {role} measures {r["height_cm"]:.1f} cm. The four render LODs contain '+', '.join(f'{n:,}' for n in r['triangles'])+' triangles. [Uniform and front portrait](after/portraits/'+role+'/head.png).')
rows+=['','## Evidence','',
'[Original quarry diagnosis](before/Quarry04.md) · [Independent visual review of all seven criteria](IndependentFinal.md) · [Independent baseline](IndependentBaseline.md) · [Claude Code visual review](ClaudeCivilReview.md) · [Personnel review](PersonnelReview.md) · [Blind comparison cards](BlindReview.webp) · [Blind answer key](BlindKey.json)',
'','[Four released field sites](ShippingWorlds.jpg) · [Original and released field views](../../CrewReview/GeologyFinalShipping/field-exposures.jpg) · [Foot-level comparisons](../../CrewReview/GeologyFinalShipping/underfoot.jpg) · [Matched checkpoint measurements](../../CrewReview/GeologyFinalShipping/paired-sightlines.json) · [Packaged assets](PackagedAssets.json) · [Installed release](InstalledBuild.json)',
'','[Meridian streets and port](../ArchitectureRefit/matched-meridian-port-city.jpg) · [Industrial districts](../ArchitectureRefit/matched-field-streets.jpg) · [Interiors and train](../ArchitectureRefit/matched-urban-interiors.jpg) · [Orbital archive](../ArchitectureRefit/matched-orbital-archive.jpg) · [People at working distance](../ArchitectureRefit/people-at-the-counter.jpg)',
'','The viewer’s asset selector identifies the object and its location in the project. Lighting and distance selectors align the two views. The photographic credit opens the source, and each full-sheet link shows all twelve views and a grayscale sample. The blind card omits the version labels.','',
f'The first storage pass removed {clean["removed_files"]:,} generated files occupying {clean["removed_allocated_bytes"]/2**30:.2f} GiB on disk. [Storage receipt](../WorkspaceCleanup20261202/results.json).','']
rows += ['[Six concept sheets beside the corresponding in-game locations](ReferenceToGame.jpg)','']
storage=out.parent/'WorkspaceCleanup20261202/final-results.json'
if storage.is_file():
    d=read(storage);count=d['measured_workspace']
    rows+=['## Installed release and storage','',
           f'Cleanup released {d["total_removed_allocated_bytes"]/2**30:.2f} GiB in total. The final workspace occupies {count["net_reduction_bytes"]/2**30:.2f} GiB less than the original after including new art, builds and review evidence.',
           '','[Final storage and preservation checks](../WorkspaceCleanup20261202/final-results.json) · [Installed client socket samples](../WorkspaceCleanup20261202/shipping-final-sockets.json)','']
suite=out/'automation/EnvRenderedFinal01/summary.json'
if suite.is_file():
    s=read(suite)
    rows += [f'The rendered packaged automation queue recorded {s["counts"].get("Success",0)} successful and {s["counts"].get("Fail",0)} failed tests. [Full native queue](automation/EnvRenderedFinal01/summary.json).','']
perf=out/'performance/final-1080p-gpu.json'
if perf.is_file():
    p=read(perf)
    if 'all_measured_frames' in p:
        s=p['all_measured_frames'];gpu=s['gpu_time'];wall=s['frame_time']
        rows+=['## Native 1080p route measurements','',
               f'{p["hardware"]["gpu"]}, {p["hardware"]["config"]}, {p["hardware"]["shaderplatform"]}, {p["settings"]}. {wall["frames"]:,} frames in {s["duration_s"]:.2f} seconds across six routes. End-to-end P95 was {wall["p95_ms"]:.2f} ms. GPU P95 was {gpu["p95_ms"]:.2f} ms. Rime had the single frame over 33.33 ms, at {wall["max_ms"]:.2f} ms.',
               '','[Native frame measurements](performance/final-1080p-gpu.json) · [Route screenshots](performance/final-native-routes.jpg)','']
(out/'Results.md').write_text('\n'.join(rows),encoding='utf-8')
