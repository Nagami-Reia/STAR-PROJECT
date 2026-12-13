"""Create a local Markdown contact sheet against the unmodified Windows game."""
from pathlib import Path
from collections import Counter
import json
review=Path(__file__).resolve().parents[2]/'Build/ArtReview'
def read(name):return json.loads((review/(name+'.json')).read_text(encoding='utf-8'))
stats=read('Review')
checks=read('SourceChecks')
cook=read('CookAudit')
registry=read('registry')['meshes']
tests=stats['Acceptance']['tests']
counts=Counter(tests.values())
baseline=cook['before']
new=cook['after']
presentation=[
    ('调查船侧面','04-entry-side','检查条带是否与舱门分离，以及机翼、机腹、四个支脚的投影。'),
    ('登船和宇航服','Ship-boarding','检查织带、外袋和肩背姿势，以及人物与船体的遮挡。'),
    ('压力舱口','10-threshold','观察右侧金属压边、密封条、锁扣和机身表面的紧固件。'),
    ('列车进站侧','Train-platform','对照端部整流罩、车窗压条、腰线和登车开口。'),
    ('列车内部','Train-forward','检查视野、车窗和座椅之间的明暗层次。'),
    ('空间站通道','Station-lock-exit','检查梁柱、压脚、拉丝金属扶手和人物背部。'),
    ('空间站柜台','Station-archive','检查台面亮度、仪器和背后文件格。'),
    ('机翼俯视','05-plan','观察翼面蒙皮与分段涂层。'),
    ('排气尾流','20-full-thrust','检查近喷口的亮部层次、外缘变化和背景可见度。')]
rows=['# 远星 · Windows 画面对照','',
      '[三维资产清单](../../Docs/Art/Models.md) · [制作流程](../../Docs/Art/Workflow.md) · [运行打包版](Delivery/Windows/StarProject.exe)','',
      '左列为原有 Windows 构建 30-Homebound，右列为本地新构建。图像均来自游戏内相机，分辨率 1280 × 720。'
      '视角按同一路线设置，人物动作与界面提示受帧时序影响。','',
      '## 资产和测试','',
      f"- 工程共有 {stats['meshes']} 个三维网格。原包包含 {baseline['meshes']-len(baseline['missing_meshes'])} 个，新包包含 {new['meshes']-len(new['missing_meshes'])} 个。",
      f"- 原包和新包都未收录的工程网格为 {', '.join(sorted(set(new['missing_meshes'])&set(baseline['missing_meshes'])))}。",
      f"- Windows 自动化测试通过 {counts['Success']} / {len(tests)} 项。两条截图路线共保存 {sum(len(stats[t]['screens']) for t in ('CraftFinal','RouteFinal'))} 个机位。",
      f"- 虚拟阴影贴图警告在自动化测试中出现 {stats['Acceptance']['vsm_warnings']} 次，飞船巡检中出现 {stats['CraftFinal']['vsm_warnings']} 次，跨场景巡检中出现 {stats['RouteFinal']['vsm_warnings']} 次。",'',
      '虚拟阴影警告涉及非 Nanite 网格的标记队列溢出，可能增加渲染耗时。原包与新包还都记录过静态物体间创建关节的物理警告。'
      'Coldstep 的夜间进近镜头偏暗，Redbank 廊道视角有遮挡。柜台和外廊的材质可用下方单独采集的近景检查。','',
      '[测试日志](Acceptance/Run.log) · [飞船巡检](CraftFinal/Run.log) · [跨场景巡检](RouteFinal/Run.log) · [构建日志](Delivery.log) · [打包资源核对](CookAudit.json) · [几何检查](SourceChecks.json) · [贴图检查](SurfaceChecks.json)','',
      '| 模型 | LOD0 | LOD1 | LOD2 | 非流形边 | 退化面 | 退化 UV |',
      '|---|---:|---:|---:|---:|---:|---:|']
for k,d in checks.items():
    obj=next(m for p,m in registry.items() if p.endswith('/'+k))
    sizes=' | '.join(f'{v:,}' for v in obj['triangles'])
    rows.append(f"| {k} | {sizes} | {d['nonmanifold_edges']} | {d['degenerate_faces']} | {d['degenerate_uv']} |")
if stats['issues']:
    rows+=['','## 需复核的项目','']+['- '+problem for problem in stats['issues']]
rows+=['','## 参考与实机','', '![美术参考板](../../ArtSource/ReferencePlates/FieldService/Direction.png)','',
      '![左侧原版，右侧新版](Comparison.png)','',
      '[飞船细节对照](CraftCompare.png) · [飞船全部机位](CraftSheet.png) · [跨场景全部机位](RouteSheet.png)','']
for caption,key,note in presentation:
    a,b=('Original','CraftFinal') if key[0].isdigit() else ('RouteBase','RouteFinal')
    rows += ['### '+caption,'',note,'','| 原版 | 本次构建 |','|---|---|',
             f'| ![原版{caption}]({a}/{key}.png) | ![新版{caption}]({b}/{key}.png) |','']
rows+=['## 新增近景','',
    '聚落近景使用与地图一致的坐标原点。旧版巡检曾把部分相机送到场景之外，因此下列镜头只展示当前构建。','',
    '| 位置 | 外景或整体 | 细节 |','|---|---|---|']
for name,left,right in [('采石场','Quarry-joints','Quarry-bore')]+[(c,c+'-bays',c+'-service') for c in ['Redbank','Coldstep','Ashgate']]:
    rows.append(f'| {name} | ![{name}环境](RouteFinal/{left}.png) | ![{name}近景](RouteFinal/{right}.png) |')
rows+=['','## 全部巡检机位','']
for part in ('CraftFinal','RouteFinal'):
    rows+=[' · '.join(f'[{Path(p).stem}]({part}/{p})' for p in stats[part]['screens']),'']
rows+=['## 测试明细','','| 测试 | 结果 |','|---|---|']
rows += [f'| {k} | {result} |' for k,result in sorted(tests.items())]
(review/'Comparison.md').write_text('\n'.join(rows)+'\n',encoding='utf-8')
print('Windows captures',counts,'review entries',len(rows))
