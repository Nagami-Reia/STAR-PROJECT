"""Build the two-page handover from packaged-game evidence."""
import argparse
import html
import json
from pathlib import Path
import pymupdf as fitz

ROOT = Path(__file__).resolve().parents[2]
EVIDENCE = ROOT / "Build/Evidence"
DOCS = ROOT / "Docs/Overnight"

def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))

def make(args):
    doc = fitz.open()
    font = fitz.Archive("C:/Windows/Fonts")
    css = """@font-face{font-family:local;src:url(simhei.ttf)}*{font-family:local}body{font-size:10.7pt;color:#1d3037;line-height:1.42}h1{font-size:25pt;color:#124858;margin:2pt 0 8pt}h2{font-size:15pt;color:#14645d;margin:12pt 0 3pt}p{margin:3pt 0}table{border-collapse:collapse;width:100%}td,th{padding:4pt 5pt;border-bottom:1px solid #c5d5d1;text-align:left}th{background:#e9f0ed}"""
    def page(number, title, detail):
        p=doc.new_page(width=595,height=842)
        p.draw_rect(fitz.Rect(28,25,567,29),color=None,fill=(.10,.39,.36))
        body=f"<p>远星　/　2026 年 12 月 3 日　　　　　　　　　　　　　飞行记录　{number} / 2</p><h1>{title}</h1>{detail}"
        remaining,scale=p.insert_htmlbox(fitz.Rect(36,41,559,598 if number == 1 or getattr(args, "details", None) else 765),body,css=css,archive=font,scale_low=.87)
        if remaining<0: raise RuntimeError("Page overflow")
        return p
    val=read(ROOT/"Tools/Ephemeris/data/Validation.json")
    rows="".join(f"<tr><td>{b['name']}</td><td>{b['sma']/1e6:.2f}</td><td>{b['period_days']:.5f}</td><td>{b['surface_k']:.0f}</td><td>{b['year_error_km']:.4f}</td></tr>" for b in val["bodies"])
    idx=read(EVIDENCE/args.suite/"Report/index.json")
    film=read(args.movie.with_suffix(".json"))
    one=page(1,"从 Meridian 飞到 Ferrum", f"""
    <p>{html.escape(args.archive)} · Windows 开发构建 · RTX 5060 Laptop</p>
    <h2>第一次出航</h2><p>在 Meridian 机场步行到调查船，按 F 登机、开门和入座，F1 切换视角。按住空格爬升至约 1 km。用 Y 选中 Ferrum，J 进入巡航，O 打开星图。接近 Redbank 时确认起落架已放下（G 切换），按住 Alt 和 Ctrl 缓降至接地。</p>
    <p>在停机坪依次按 F2、3、Enter 进入 Air Cover，驾驶 Tern 护送六人返航。在 Tern 上按 F1 切换座舱与追尾，Q 查看机翼和机尾，G 接管飞行。左右表显示地速和油量，中央显示姿态、高度与升降速度。任务分三段，失利后按 Enter 重试。</p>
    <h2>各地委托</h2><p>Meridian 的 Tern 修复三段公共铁路信号，Ferrum 的救援任务接回六名调查员。Rime 的 Wisp 运送冰芯，R 切换冷却器。Cinder 的 Bale 实测两处熔岩层，按 1 或 2 批准运输路线。轨道站值班时要在食期间维持电力，给渡船留下 52 Wh。另有四项地质调查。</p>
    <h2>恒星和四颗行星</h2><p>恒星半径 81,000 km，温度 2,591 K，光度为太阳的 0.00055 倍，引力参数为 120 亿 km³/s²。系统年龄取 20 亿年，四颗行星同步自转。</p>
    <table><tr><th>行星</th><th>半长轴<br>百万 km</th><th>公转周期<br>地球日</th><th>地表<br>K</th><th>年末位置差<br>km</th></tr>{rows}</table>
    <p>GMAT 运行八轮，末轮轨迹变化 8.1 m。独立五体积分 DOP853 与 GMAT 全年最大偏差 1.5431 km。游戏插值中点最大误差 20.72 m。60 年积分中四轨道的径向范围始终分离。</p>""")
    def metric(profile):
        p=EVIDENCE/profile/"frame-times.json"
        if not p.exists():return "本构建尚无有效读数"
        v=read(p)
        return f"帧时 P95 {v['frame_time']['p95_ms']:.2f} ms，GPU P95 {v['gpu_time']['p95_ms']:.2f} ms，进程显存峰值 {v['process_dedicated_peak_mib']:.0f} MiB"
    endurance=html.escape(getattr(args,"endurance","一小时停泊、轨道与空间站重载记录见验收目录。"))
    two=page(2,"实测结果与未完成项目",f"""
    <h2>交付构建</h2><p>自动化套件记录 {idx['succeeded']} 项直接通过、{idx['succeededWithWarnings']} 项带警告通过、{idx['failed']} 项失败、{idx['notRun']} 项未运行。{html.escape(args.tests)}</p>
    <p>实机长片从 Meridian 机场服务区开始，连续拍到 Ferrum 护航结束，共 {int(film['seconds']//60)} 分 {film['seconds']%60:.1f} 秒。游戏实际渲染 {film['rendered']:,} 帧，按 {film['encoded_fps']} fps 输出。实录帧间隔 P95 为 {film['capture_p95_ms']:.2f} ms，最长 {film['longest_frame_ms']:.1f} ms。</p>
    <h2>1080p 性能</h2><p>Meridian 街面　{metric(args.street)}。<br>{"三段护航" if args.combat else "16 架民用机编队"}　{metric(args.fleet)}。目标为 P95 ≤ 16.67 ms，显存低于 8 GiB。</p>
    <h2>物理与实机检查</h2><p>调查船满载推进剂 1,450 kg，耗尽后重心前移 30.8 cm。Cinder 在升力系数为 1 时需约 676 m/s 才能靠机翼支撑满载船重。四地空气均无氧，推进剂自带氧化剂。在真空中仍能听见机体结构传声和无线电。</p>
    <p>{endurance}Rime 的 289 点地形对照中，P95 高差从 4.38 m 降至 1.39 m。三机九张正交轮廓与参考图的重叠度为 96.5% 至 99.6%。</p>
    <p>{html.escape(getattr(args,"observations",""))}</p>
    <h2>独立复查与未完成内容</h2><p>{html.escape(args.review)}</p>
    <p>目前有一项空战护航，含机炮、主动雷达弹、红外弹、箔条和热诱弹。交战按预设航线推进，命中采用简化判定。其余战斗任务、专属王牌、地面作战、分部件损伤和 16 机与 20 枚导弹同场的实测仍缺。四地场景还需补充细节。失速与尾旋包线仍待验证，全资产、多光照和双向路线也未完成两轮无新增问题的检查。</p>""")
    one=doc[0]
    if args.profile:
        for i,(filename,caption) in enumerate((("00-Meridian-courier-court.png","Meridian 机场服务区"),("07-airspace-secure.png","Redbank 上空，无线电传来六人平安的消息"))):
            photo=EVIDENCE/args.profile/filename
            if not photo.is_file():continue
            x=36+i*264
            one.insert_image(fitz.Rect(x,606,x+249,746),filename=str(photo))
            one.insert_htmlbox(fitz.Rect(x,748,x+249,772),caption,css=css,archive=font)
    links=[("游戏",ROOT/"Build/Overnight"/args.archive/"Windows/StarProject.exe"),("实机影片",args.movie),("问题清单",DOCS/"Issues.csv"),("实机对照",DOCS/"Comparisons.md")]
    for i,(label,target) in enumerate(links):
        if not target.is_file():raise FileNotFoundError(target)
        rect=fitz.Rect(36+i*131,778,157+i*131,803)
        one.insert_htmlbox(rect,label,css=css+"body{color:#14645d}",archive=font)
        one.insert_link({"kind":fitz.LINK_URI,"from":rect,"uri":target.resolve().as_uri()})
    scope=doc[1]
    for i,(photo,caption) in enumerate(getattr(args,"details",())):
        x=36+i*264
        scope.insert_image(fitz.Rect(x,606,x+249,746),filename=str(photo))
        scope.insert_htmlbox(fitz.Rect(x,748,x+249,772),caption,css=css,archive=font)
    extras=[("验收记录",DOCS/"Coverage.md")]
    for title,filename in [("护航短片","AirCover.mp4"),("手动飞行","ManualFlight.mp4"),("慢放","Countermeasures.mp4")]:
        target=args.movie.parent/filename
        if target.is_file():
            extras.append((title,target))
    for i,(label,target) in enumerate(extras):
        area=fitz.Rect(36+i*131,778,157+i*131,803)
        scope.insert_htmlbox(area,label,css=css+"body{color:#14645d}",archive=font)
        scope.insert_link({"kind":fitz.LINK_URI,"from":area,"uri":target.resolve().as_uri()})
    doc.subset_fonts();doc.save(args.output,garbage=4,deflate=True)
if __name__=="__main__":
    p=argparse.ArgumentParser()
    for key in ("archive","suite","street","fleet","tests","review"):p.add_argument("--"+key,required=True)
    p.add_argument("--movie",type=Path,required=True)
    p.add_argument("--output",type=Path,default=DOCS/"晨间报告.pdf")
    p.add_argument("--endurance",default="一小时停泊、轨道与空间站重载记录见验收目录。")
    p.add_argument("--profile");p.add_argument("--combat",action="store_true")
    p.add_argument("--observations",default="")
    p.add_argument("--detail",dest="details",nargs=2,action="append",default=[],metavar=("PHOTO","CAPTION"))
    args=p.parse_args()
    if len(args.details)>2:p.error("The second page fits two photos")
    make(args)
