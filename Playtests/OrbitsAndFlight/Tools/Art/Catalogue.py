"""Build the game artist's work list from UE's registry, source exports and procedural builders."""
from pathlib import Path
import csv, json, subprocess, re, collections

root=Path(__file__).resolve().parents[2]
dest=root/'Docs/Art'
dest.mkdir(exist_ok=True)
data=json.loads((root/'Build/ArtReview/registry.json').read_text())
meshes=data['meshes']
on_disk={'/Game/'+f.relative_to(root/'Content').with_suffix('').as_posix() for f in (root/'Content/Survey').rglob('*.uasset')}
assert not on_disk-set(data['packages']),sorted(on_disk-set(data['packages']))
assert all(k in on_disk for k in meshes)
baseline='f2376f975a90a7baff00b1c1de5064c196fa1e49'
def git(*args):
    return subprocess.check_output(['git',*args],cwd=root).decode().splitlines()
def paths(files):
    return {'/Game/'+f[len('Content/'):-len('.uasset')] for f in files if f.endswith('.uasset')}
original=paths(git('ls-tree','-r','--name-only',baseline,'--','Content/Survey'))
edits=paths(git('diff','--name-only',baseline,'--','Content/Survey'))|(on_disk-original)
def connections(material):
    result=[]
    while material and material not in result:
        result.append(material)
        material=data['parents'].get(material)
    return result
src=root/'Source/StarProject'
code={f.stem:f.read_text(encoding='utf-8-sig') for f in sorted(src.glob('*.cpp'))}
refs=collections.defaultdict(list)
for folder in ('ArtSource','Content/SurveyData'):
    for f in sorted((root/folder).rglob('*')):
        if f.suffix.lower() in ('.fbx','.blend','.obj','.glb','.gltf'):
            refs[f.stem.casefold()].append(f.relative_to(root).as_posix())
internal_count=sum(map(len,refs.values()))
depot=root.parent/'Production/Modeling'
if depot.is_dir():
    for f in sorted(depot.rglob('*')):
        if f.suffix.lower() in ('.blend','.obj','.fbx'):
            refs[f.stem.casefold()].append('../'+f.relative_to(root.parent).as_posix())
external_count=sum(map(len,refs.values()))-internal_count
matched=sum(any(f.lower().endswith('.fbx') for f in refs.get(k.rsplit('/',1)[-1].casefold(),())) for k in meshes)
def family(key):
    path=key.removeprefix('/Game/Survey/')
    if path.startswith('Crew/') or path.endswith(('OrbitalArchivist','SurveyDeskClerk')):return '人物、服装与携行装备'
    cat=path.split('/')[0]
    if cat=='Architecture' and '/' in path[13:]:return '公共设施、工具与工位'
    return {'CrewCabin':'勘探船、舱内与登船机构','Ship':'飞船外壳、起落架与机械部件','Fleet':'港区机群与附属资产',
            'StationArt':'轨道站与气闸','Geology':'岩石与采石场','FieldArt':'地质露头与勘察面','Architecture':'城市、场站与工业建筑',
            'SettlementArt':'聚落、展厅与矿井','Workshop':'维修工具','Transit':'列车','WorldKits':'行星、车站与档案馆组合件'}.get(cat,cat)
groups=collections.defaultdict(list)
slotcount=collections.Counter()
coverage=collections.Counter()
with (dest/'Models.csv').open('w',encoding='utf-8-sig',newline='') as f:
    w=csv.writer(f)
    w.writerow(['用途','UE 资源路径','UE 类型','网格文件','LOD 数','各 LOD 三角面数','UV 通道','包围球半径 cm','材质槽','直接变更槽','仅父材质变更槽','UE 材质路径（按槽顺序）','同名源文件候选','含名称的运行时代码'])
    for key,d in sorted(meshes.items()):
        name=key.split('/')[-1]
        ref=[s+'.cpp' for s,text in code.items() if re.search(r'(?<!\w)'+re.escape(name)+r'(?!\w)',text)]
        mats=[m for n,m in d['slots']]
        slotcount.update(mats)
        change='新增' if key not in original else '更新' if key in edits else '沿用'
        direct=sum(m in edits for m in mats)
        inherited=sum(m not in edits and any(t in edits for t in connections(m)) for m in mats)
        coverage[change]+=1
        coverage['受影响的网格']+=bool(direct+inherited)
        coverage['直接变更槽']+=direct
        coverage['继承变更槽']+=inherited
        w.writerow([family(key),key,d['class'],change,d.get('skeletal_lods',len(d.get('triangles',[]))),
                    ' / '.join(map(str,d.get('triangles',[]))),d.get('uv',''),d.get('radius',''),
                    len(mats),direct,inherited,' | '.join(mats),' | '.join(refs.get(name.casefold(),[])),' | '.join(ref)])
        groups[family(key)].append(name)
with (dest/'Sources.csv').open('w',encoding='utf-8-sig',newline='') as f:
    w=csv.writer(f)
    w.writerow(['制作源文件','同名 UE 网格候选'])
    for k,paths in sorted(refs.items()):
        for path in paths:
            w.writerow([path,' | '.join(p for p in meshes if p.split('/')[-1].casefold()==k)])
procedural={
'SurveyWorld':'恒星光球、星空、行星六面地块、着陆区',
'CelestialSky':'四行星的远景球面和星空位置',
'SurveySurfacePatch':'脚下精细地形、边沿与接地过渡',
'ApproachSurface':'近地飞行时的远近地表拼接',
'FerrumSurface':'Ferrum 地表、岩脊与矿区地貌',
'SurveyGeology':'六族岩石的实例与地层分布',
'DistrictGeology':'矿区岩层和采样面',
'FieldDebris':'裸露地质碎屑、块石',
'QuarryBasaltOutcrop':'Quarry 04 切面和岩芯',
'SurveySettlement':'交易所、样品设施、风蚀石标本',
'SurveyFieldDistrict':'四星调查区、储罐、管线和矿点',
'FieldRoadway':'道路、弯道与路肩',
'SurveyPort':'空港、停机坪、站厅、导轨、快线与城市体块',
'CivilArchitecture':'建筑模块、立面与场地装配',
'CivilShiftCrew':'值班人员、推车及维修工位',
'ExpeditionGameplay':'地面测量标杆、样区边界和标签',
'FieldShift':'外星聚落的设备与现场工作区',
'PortFieldEquipment':'空港运输、观察支架及样品转运装置',
'CivicPromenade':'城市步道、临街建筑与市政设施',
'SurveyOrbitalStation':'轨道站主体、泊位、通道、档案区',
'BerthGangway':'泊位登船廊桥',
'BoardingExtensionVisual':'登船梯延长段与扶手',
'ShipMechanisms':'机身、起落架、登船梯和尾部动态效果',
'SurveyShip':'舱体、飞行操纵件、探针与隐形接地代理',
'SurveyWalker':'步行角色与交互部件',
'SurveySuit':'骨骼姿势、头盔和四肢装配',
'CrewTraversal':'舱内外人物、扶手和脚踏接触',
'FieldPersonnel':'前台与档案员',
'PortFlightOperations':'港区飞行器和地面调度',
'PortAirBattle':'护航场景机群',
'PortAirEffects':'护航场景动态特效',
'SurveyMode':'角色与场景启动装配',
'ServiceMediumComponent':'移动工装、油液与软质部件',
'SurveyArt':'模块安装与替换',
'SurveyRegolith':'地表颗粒与扬尘'}
ls=['# 远星 · 四行星版三维资产目录','',
    '以可编辑的 CrewDevelopment 工程为准。一个网格可以包含多个零件，也可被多个地点重复实例化。目录保留备用模型，实际装配以场景和运行时代码为准。',
    '',f"共 {len(meshes)} 个网格，含 {sum(d['class']=='StaticMesh' for d in meshes.values())} 个静态网格、{sum(d['class']=='SkeletalMesh' for d in meshes.values())} 个骨骼网格。工程内有 {internal_count} 份三维源文件或运行时几何数据。"
    +(f"同级目录 `../Production/Modeling` 另有 {external_count} 份制作文件。" if external_count else '')
    +f"共为 {matched} 个网格找到同名 FBX。",
    '', '[逐件网格、LOD、UV、材质和代码索引](Models.csv) · [Blender、FBX 和 OBJ 源文件](Sources.csv) · [制作和验收流程](Workflow.md)','',
    '同名源文件和源码字符串用于定位。动态拼接路径、合并导出与运行时材质覆盖请结合下方装配入口检查。','',
    '## 与本地原版 f2376f9 的差异','',
    f"新增 {coverage['新增']} 个网格，更新 {coverage['更新']} 份已有网格，沿用 {coverage['沿用']} 份原几何。"
    f"共有 {coverage['受影响的网格']} 个网格使用了变化的材质或父材质。"
    f"在 {sum(slotcount.values())} 个材质槽中，{coverage['直接变更槽']} 个直接指向变更文件，{coverage['继承变更槽']} 个通过父材质继承变化。",'',
    '按 UE 保存的材质绑定关系统计。共享材质会影响多个网格，实例上的参数与运行时代码会影响最终可见效果。'
    '角色骨骼网格的 LOD 数取自骨骼编辑器，静态网格专有的统计栏留空。','',
    '| 新制或修改的几何 | 用途 | 游戏源文件 |','|---|---|---|',
    '| PressureCollar | 登船舱口压边、密封与锁扣 | [Blender](../../ArtSource/FieldService/PressureCollar.blend) |',
    '| SurveySatchels | 随胸骨移动的背包外袋 | [Blender](../../ArtSource/FieldService/SurveySatchels.blend) |',
    '| ExpressCoachwork | 列车驾驶端外罩、侧板与玻璃压条 | [Blender](../../ArtSource/FieldService/ExpressCoachwork.blend) |',
    '| FieldHallBays | 聚落办事处廊柱、顶棚与储物柜 | [Blender](../../ArtSource/FieldService/FieldHallBays.blend) |',
    '| GalleryRibs | 空间站舱壁肋架、管线与扶手 | [Blender](../../ArtSource/FieldService/GalleryRibs.blend) |',
    '| QuarryBasalt | 采石场天然断面、节理和钻孔 | [Blender](../../ArtSource/FieldService/QuarryBasalt.blend) |',
    '','## 工程网格','']
for category,names in sorted(groups.items(),key=lambda x:-len(x[1])):
    ls += [f'### {category}（{len(names)}）','', '、'.join(f'`{n}`' for n in names),'']
ls+=['## 运行时生成与装配','','| 场景或构件 | C++ 入口 |','|---|---|']
for name,desc in procedural.items():
    assert name in code,name
    ls.append(f'| {desc} | [{name}](../../Source/StarProject/{name}.cpp) |')
for f in sorted((root/'Content/SurveyData').glob('*.obj')):
    ls.append(f'| {f.stem} 几何数据 | [{f.name}](../../Content/SurveyData/{f.name}) |')
ref='ca1b280a31e23c3aabb1848776129048af0655b6'
main=git('ls-tree','-r','--name-only',ref,'--','ArtSource','Content')
ls+=['','## GitHub 根工程补充资产','',f'[主线 {ref}](https://github.com/zhanbo1208/STAR-PROJECT/tree/{ref}) 的额外 FBX 和 SM_ 网格文件，按文件名合并。这里列出该版本的差异，不计入四行星工程。','']
seen=set()
for f in main:
    p=Path(f)
    if not (p.suffix=='.fbx' or (p.suffix=='.uasset' and p.stem.startswith('SM_'))): continue
    if (root/f).exists() or p.stem in seen: continue
    ls.append(f'- [{p.stem}](https://github.com/zhanbo1208/STAR-PROJECT/blob/{ref}/{f})')
    seen.add(p.stem)
(dest/'Models.md').write_text('\n'.join(ls)+'\n',encoding='utf-8')
print(len(meshes),'meshes',len(slotcount),'material bindings',len(seen),'additional upstream names')
