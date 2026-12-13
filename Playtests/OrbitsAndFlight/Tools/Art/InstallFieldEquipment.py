"""Import the registered ore surfaces and field equipment, retaining interaction volumes."""
from pathlib import Path
import json,runpy
import unreal as u
root=Path(__file__).resolve().parents[2]
rebuild=runpy.run_path(str(root/'Tools/Art/ReimportGeometry.py'))['rebuild']
rebuild('GeologyForms','FieldArt',['Ferrum_'+k for k in ('MineExposure','FirstSampleFace','SecondSampleFace')],tolerance=15.,source_uvs=2)
for path in ('Architecture/FieldShift','Architecture/FieldInstruments'):
    parts=json.loads((root/'ArtSource'/path/'geometry.json').read_text())
    rebuild(path,path,list(parts),tolerance=3.)
u.log('REFIT field equipment saved')
