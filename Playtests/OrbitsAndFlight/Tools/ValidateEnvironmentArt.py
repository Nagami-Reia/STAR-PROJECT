"""Audit the actual UE bindings, source maps, physical scale and Blender mesh evidence."""
import argparse
import json
from pathlib import Path
import re
import numpy as np
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
EVIDENCE=ROOT/'Build/Evidence/EnvironmentReview'

def read(p):return json.loads(p.read_text(encoding='utf-8-sig'))
def measures(paths):
    color=np.asarray(Image.open(paths['color']).convert('RGB'),dtype=np.float32)
    normal=np.asarray(Image.open(paths['normal']).convert('RGB'),dtype=np.float32)/127.5-1
    orm=np.asarray(Image.open(paths['orm']).convert('RGB'),dtype=np.float32)/255
    luma=color@np.array([.2126,.7152,.0722],dtype=np.float32)
    dielectric=orm[:,:,2]<.5
    if color.shape[:2]!=orm.shape[:2]:
        raise ValueError('Color and masks have different dimensions '+str(paths))
    base=luma[dielectric]
    frac=float(np.mean((base>=30)&(base<=240))) if base.size else 1.
    rough=float(orm[:,:,1].std())
    metal=float(np.mean((orm[:,:,2]<=.1)|(orm[:,:,2]>=.9)))
    length=float(np.median(np.linalg.norm(normal,axis=2)))
    return {'texture_px':list(color.shape[1::-1]),'roughness_sd':round(rough,5),'metal_binary_fraction':round(metal,5),'dielectric_luma_30_240_fraction':round(frac,5),'normal_median_length':round(length,5),'pass':rough>=.035 and metal>=.95 and frac>.5 and .9<=length<=1.1}

def audit(phase):
    out=EVIDENCE/phase
    frames=read(out/'frames.json'); bindings=read(out/'bindings.json')
    textures=read(out/'textures.json') if (out/'textures.json').exists() else {}
    groups=[]
    src=ROOT/'ArtSource/Workshop'
    for name,row in read(src/'Scans.json').items():
        maps=row['maps']
        groups.append(('Workshop/'+name,{'color':src/maps['Color']['file'],'normal':src/maps['Normal']['file'],'orm':src/name/('T_'+name+'_CalibratedORM.png')},row['dimensions_mm'][0]/1000 if len(row['dimensions_mm'])==2 else None,row['source']))
    src=ROOT/'ArtSource/Architecture'
    glass=ROOT/'ArtSource/Workshop/Glazing'
    if (glass/'Source.json').exists():
        meta=read(glass/'Source.json')
        groups.append(('Workshop/Glazing',{k:glass/('T_Glazing_'+v+'.png') for k,v in [('color','Color'),('normal','Normal'),('orm','ORM')]},meta['tile_m'],meta['source']))
    ready=read(src/'GameFinishes.json') if (src/'GameFinishes.json').exists() else {}
    for name,row in read(src/'Finishes.json').items():
        maps=row['maps']
        paths={k:src/ready[name]['files'][v]['path'] if name in ready else src/'Finishes'/maps[v]['file'] for k,v in [('color','Color'),('normal','Normal'),('orm','ORM')]}
        groups.append(('Architecture/'+name,paths,row['tile_metres'][0],row['url']))
    src=ROOT/'ArtSource/GeologyScans'
    for name,row in read(src/'Sources.json')['scans'].items():
        maps=row['maps']
        field=src/maps['ARM']['local'].replace('ARM.jpg','FieldARM.png')
        if not field.exists():continue
        groups.append(('Geology/'+name,{'color':src/maps['Color']['local'],'normal':src/maps['Normal']['local'],'orm':field},row['scan_size_m'][0],row['url']))
    for p in src.glob('*FaceColor.png'):
        groups.append(('Geology/'+p.stem[2:-5],{'color':p,'normal':p.with_name(p.name.replace('Color','Normal')),'orm':p.with_name(p.name.replace('Color','ARM'))},None,'Derived from recorded geological source scans'))
    staff=ROOT/'ArtSource/FieldPersonnel'
    optics=staff/'Optics'
    for path in sorted(optics.glob('*_ORM.png')):
        label=path.stem.removesuffix('_ORM')
        colors=list(staff.glob('*/'+label+'.png')) or [optics/(label+'_Color.png')]
        groups.append(('FieldPersonnel/'+label,{'color':colors[0],'normal':optics/(label+'_Normal.png'),'orm':path},None,'Field personnel optical finish at character UV coordinates'))
    scans={}
    for name,paths,span,reference in groups:
        sample=measures(paths)
        sample.update({'paths':{k:str(p.relative_to(ROOT)).replace('\\','/') for k,p in paths.items()},'source':reference,'tile_m':span,'physical_px_m':round(sample['texture_px'][0]/span,1) if isinstance(span,(float,int)) and span>0 else None})
        scans[name]=sample
    def classify(path):
        n=path.rsplit('.',1)[-1].lower()
        if n.startswith('t_staff'):
            if n.endswith(('skin','eye','grain')):return 'color'
            if n.endswith('skindetail'):return 'roughness'
        if any(s in n for s in ('normal','relief','nor_dx')):return 'normal'
        if any(s in n for s in ('orm','rough','_arm','facearm','rockarm','tilesarm','02arm','gravelarm','mask')) or n.endswith('arm'):return 'roughness'
        if any(s in n for s in ('color','colour','albedo','diffuse','basecolor','_diff','pigment')):return 'color'
        return 'other'
    inspected={}
    for name,graph in bindings.items():
        missing=[k for k in ('color','normal','roughness') if not any(classify(p)==k for p in graph.get(k,[]))]
        bad=[]
        for paths in graph.values():
            for path in paths:
                if path not in textures:continue
                t=textures[path];ch=classify(path)
                if ch=='normal' and (t['srgb'] or 'NORMALMAP' not in t['compression']):bad.append(path)
                if ch=='roughness' and t['srgb']:bad.append(path)
                if ch=='color' and not t['srgb']:bad.append(path)
        inspected[name]={'missing':missing,'wrong_import':sorted(set(bad)),'pass':not missing and not bad}
    geometry={}
    sheets=sorted((EVIDENCE/'geometry').glob('*.json'),key=lambda p:(p.stem in ('FieldPersonnel','GeologyForms') if phase=='after' else False,p.name))
    for path in sheets:
        if phase=='before' and path.stem in ('FieldPersonnel','GeologyForms'):continue
        for f,record in read(path)['files'].items():
            name=Path(f).stem
            if 'Distant/' in f:continue
            geo=record['surfaces']
            if not geo:continue
            edges=sum(g['welded_manifold_edges'] for g in geo);hard=sum(g['unbevelled_88_to_92_degree_edges'] for g in geo)
            geometry[name]={'right_angle_fraction':round(hard/max(1,edges),5),'triangles':sum(g['triangles'] for g in geo),'landmarks_m':[record['min_m'],record['max_m']],'uv_tiles_per_metre_by_material':{k:v for g in geo for k,v in g['uv_tiles_per_metre_by_material'].items()},'source':f}
    table={}
    for name,item in frames.items():
        pixels=len(list((out/name).glob('*.png')))
        geo=geometry.get(name)
        densities={}
        details={}
        for slot in item.get('slot_info',[]):
            uv=geo['uv_tiles_per_metre_by_material'] if geo else {}
            tile=uv.get(slot['name'])
            albedos=[p for p in bindings[slot['material']]['color'] if classify(p)=='color']
            if not albedos:continue
            widths=[min(t['width'],t['max_size'] or t['width']) for p in albedos if (t:=textures.get(p)) and t['width']]
            if not widths:continue
            params=slot['params']
            if params.get('SoilFrequency',0)>0:
                densities[slot['name']]=round(max(widths)*params['SoilFrequency'],1)
                details[slot['name']]=round(max(widths)*params['FaceFrequency'],1)
            elif '/Survey/Port/M_' in slot.get('base_material',slot['material']):
                # The port master projects directly in centimetres, independent of the FBX UV shells.
                pack=next((s for s in scans.values() if s['tile_m'] and any(Path(s['paths']['color']).stem==p.rsplit('.',1)[-1] for p in albedos)),None)
                if pack:densities[slot['name']]=round(max(widths)/pack['tile_m'],1)
            elif params.get('CastHardware',0.)>.5:
                densities[slot['name']]=round(max(widths)/.34,1)
            elif tile:
                densities[slot['name']]=round(max(widths)*tile*params.get('UVScale',params.get('TileRatio',params.get('Tiling',params.get('FinishTiling',1.)))),1)
        spread=max(densities.values())/min(densities.values()) if densities and min(densities.values())>0 else None
        table[name]={'views':pixels,'slots':item['slots'],'material_pass':all(inspected[m]['pass'] for m in item['slots']),'geometry':geo,'texel_density_px_m':densities,'secondary_face_px_m':details,'density_spread':round(spread,2) if spread else None}
    primary=[d for asset in table.values() for d in asset['texel_density_px_m'].values()]
    pool={'min_px_m':min(primary),'max_px_m':max(primary),'ratio':max(primary)/min(primary)} if primary else {}
    report={'phase':phase,'thresholds':{'roughness_sd':.035,'binary_metal':.95,'dielectric_luma_range':[30,240],'min_dielectric_luma_fraction':.5,'normal_median_length_range':[.9,1.1],'max_primary_density_ratio':2},'primary_density_envelope':pool,'scan_libraries':scans,'materials':inspected,'assets':table}
    (out/'audit.json').write_text(json.dumps(report,indent=1),encoding='utf-8')
    print(phase,len(frames),'assets;',sum(r['pass'] for r in inspected.values()),'/',len(inspected),'calibrated material graphs;',sum(r['pass'] for r in scans.values()),'/',len(scans),'source and derived map sets.')
    if any(a['views']!=12 for a in table.values()):raise RuntimeError('Incomplete image matrix')
    return all(x['pass'] for x in inspected.values()) and all(x['pass'] for x in scans.values()) and all(a['geometry'] and a['density_spread'] and a['density_spread']<=2 for a in table.values()) and pool.get('ratio',float('inf'))<=2
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('phase',choices=['before','after']);parser.add_argument('--gate',action='store_true')
    args=parser.parse_args()
    passed=audit(args.phase)
    if args.gate and not passed:raise SystemExit(2)
