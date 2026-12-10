"""Render the traveller's line map and publish measured packaged-game evidence."""
import csv
import json
import math
import re
import sys
from pathlib import Path

from PIL import Image,ImageDraw,ImageFont,ImageOps

root=Path(__file__).resolve().parents[2]
city=root/"Build/StationCity"
ev=city/"Evidence"
final=ev/"Final"
font_dir=Path("C:/Windows/Fonts")
def font(size,bold=False):
    return ImageFont.truetype(str(font_dir/("msyhbd.ttc" if bold else "msyh.ttc")),size)
ink="#e6f0ed"; dim="#a2b9bf"; paper="#102b3a"; teal="#77e0cb"; gold="#f4b667"; lilac="#b5a8ff"
def drawtext(g,pt,txt,size,fill=ink,bold=False,anchor="lt"):
    g.text(pt,txt,font=font(size,bold),fill=fill,anchor=anchor)
def line(g,a,b,color,width=10):
    g.line([a,b],fill=color,width=width)
def dot(g,x,y,c):
    g.ellipse((x-18,y-18,x+18,y+18),outline=c,fill="#0d222d",width=7)
def map_image():
    im=Image.new("RGB",(1800,1050),"#0b202c");d=ImageDraw.Draw(im)
    drawtext(d,(78,52),"Meridian Station",59,bold=True);drawtext(d,(667,77),"空间站公共交通图",36,teal,True)
    drawtext(d,(82,141),"主城上空 220 km   ·   固定中轴与两座旋转生活半盘",25,dim)
    d.rounded_rectangle((58,218,1740,834),27,fill=paper)
    y1,y2=390,663
    xs=[170,505,955,1410]
    for i in (0,2):line(d,(xs[i],y1),(xs[i+1],y1),teal)
    for x in range(505,954,38):line(d,(x,y1),(min(x+22,954),y1),gold,9)
    d.line([(1410,y1),(1640,y1),(1640,y2),(1410,y2)],fill=lilac,width=7)
    d.line([(1410,y1+11),(1629,y1+11),(1629,y2-11),(1410,y2-11)],fill=lilac,width=3)
    line(d,(228,y2),(1410,y2),teal)
    for x in xs:dot(d,x,y1,gold if x==955 else teal)
    for x in (228,800,1410):dot(d,x,y2,lilac if x==1410 else teal)
    def label(x,y,cn,en,below):
        drawtext(d,(x,y-88),cn,32,ink,True,"mt");drawtext(d,(x,y-43),en,19,dim,False,"mt")
        drawtext(d,(x,y+39),below,20,dim,False,"mt")
    label(170,y1,"一号码头","Dock 01","泊位 · 连接廊 · 收发舱")
    label(505,y1,"中央抵达大厅","Central Station","值班室 · 星图 · 本站平面图")
    label(955,y1,"A 区住宅庭院","Lantern Court","22 东区 · 样间 · 茶水间")
    label(1410,y1,"窗边公园","Glass Garden","三层长窗 · 阅读座 · A 站台")
    drawtext(d,(730,y1-33),"住宅电梯 01",19,gold,True,"mt")
    label(1410,y2,"B 区夜市","Kiln Market","B 站台 · 收货 · 矿样 · 热餐")
    label(800,y2,"用餐露台","Market terrace","从餐桌向外看船体")
    label(228,y2,"船坞观景台","Keel Yard","全船视角 · 合拢工位近景")
    drawtext(d,(1462,508),"跨区列车",26,lilac,True)
    drawtext(d,(1462,552),"Crossline  /  双向",17,dim)
    drawtext(d,(88,780),"实线  步行",21,teal,True);drawtext(d,(348,780),"虚线  乘梯",21,gold,True)
    drawtext(d,(609,780),"双线  乘车",21,lilac,True);drawtext(d,(1015,784),"各站按换乘关系排列，图中间距为示意。",18,dim)
    drawtext(d,(81,874),"返回自己的泊位",31,gold,True)
    drawtext(d,(82,928),"观景台 → 夜市 B 站 → 跨区列车 → 公园 A 站 → 住宅庭院 → 电梯选 Dock 01 → 沿甲板返回飞船",25)
    drawtext(d,(83,990),"F 呼车、操作设施、入座或起身。车门开启后可直接步行通过。",21,dim)
    im.save(ev/"Meridian-Station-Route.png",optimize=True)

def rows(p):
    with p.open(encoding="utf-8-sig") as f:return list(csv.DictReader(f))
def log(folder):return (folder/"run.log").read_text(encoding="utf-8-sig",errors="replace")
def pctl(vals,p):return sorted(vals)[math.floor((len(vals)-1)*p)]
def lighting():
    view_names={"court-lanterns":"住宅庭院","garden-reading":"窗边阅读位","market-awning":"夜市货摊","terrace-table":"用餐露台"}
    directory=final/"Lighting";stats={}
    for n,g,p in re.findall(r"(?:Controller: )([a-z-]+): \d+ nearby fixtures, mean luma gain ([\d.]+)/255, ([\d.]+)%",log(directory)):
        stats[n]=(float(g),float(p))
    im=Image.new("RGB",(1410,1130),"#0b202c");d=ImageDraw.Draw(im)
    drawtext(d,(42,32),"生活区照明",37,ink,True)
    drawtext(d,(42,98),"同一机位、同一旋转角。两组画面只切换该处新增灯具。",21,dim)
    drawtext(d,(607,154),"关灯",19,gold,True,"mt");drawtext(d,(1120,154),"开灯",19,teal,True,"mt")
    for i,(name,label) in enumerate(view_names.items()):
        top=194+i*226
        for x,suffix in [(342,"-unlit"),(865,"")]:
            with Image.open(directory/(name+suffix+".jpg")) as pic:
                im.paste(ImageOps.fit(pic,(498,208)),(x,top))
        drawtext(d,(45,top+35),label,26,ink,True)
        g,p=stats[name];drawtext(d,(45,top+94),f"平均亮度 +{g:.1f} / 255",19,teal)
        drawtext(d,(45,top+132),f"{p:.1f}% 采样点增加 ≥8",16,dim)
    im.save(ev/"Living-lighting.jpg",quality=94)
    return stats
def sheet():
    run=final/"Voyage"
    timing=rows(run/"frame-times.csv")
    boarded=next(float(r["wall_seconds"]) for r in timing if r["region"]=="3")
    train=next(r for r in timing if r["region"]=="3" and float(r["wall_seconds"])>=boarded+18)
    def sign(prefix):
        i=next(i for i,row in enumerate(rows(run/"walk.csv")) if row["action"].startswith("0 "+prefix))
        return run/f"{i:02d}-directory.jpg"
    panels=[(run/"03-Gantry.jpg","Dock 01 进站门架"),(run/"central.jpg","中央抵达大厅"),(sign("LANTERN COURT"),"A 区住宅庭院"),
        (next(run.glob("*-A22E-GARDEN01.jpg")),"窗边阅读位"),(run/"frames"/f"{int(train['frame']):06d}.jpg","跨区列车 · 车内"),
        (sign("KILN MARKET"),"B 区夜市"),(run/"terrace-ship.jpg","从餐桌旁望向船坞"),
        (run/"whole-ship.jpg","总装全景"),(run/"section-join.jpg","船体合拢工位")]
    im=Image.new("RGB",(1590,1160),"#0b202c");d=ImageDraw.Draw(im)
    drawtext(d,(34,25),"Meridian Station   /   第一人称实录机位",32,bold=True)
    for i,(path,title) in enumerate(panels):
        x=32+(i%3)*519;y=89+(i//3)*353
        with Image.open(path) as pic:
            im.paste(ImageOps.fit(pic,(499,281)),(x,y))
        drawtext(d,(x,y+293),title,24,teal,True)
    im.save(ev/"City-views.jpg",quality=93)
def report():
    stats=lighting();sheet()
    movie=json.loads((final/"Voyage/Recording.json").read_text())

    perf=[]
    for h in (1080,1440):
        older=rows(ev/f"Before-{h}/frames.csv");new=rows(final/f"Perf-{h}/frames.csv")
        for view in dict.fromkeys(v["view"] for v in new):
            a=[float(v["wall_ms"]) for v in older if v["view"]==view];b=[v for v in new if v["view"]==view]
            worst=max(b,key=lambda v:float(v["wall_ms"]));peak=max(float(v["local_mib"]) for v in b)
            assert len(a)==len(b)==240 and peak>0
            perf.append([h,view,pctl(a,.95),pctl([float(v["wall_ms"]) for v in b],.95),peak,int(worst["frame"]),float(worst["wall_ms"])])
    with (ev/"Performance.csv").open("w",newline="",encoding="utf-8-sig") as f:
        w=csv.writer(f);w.writerow(["height","view","baseline_p95_ms","final_p95_ms","peak_local_mib","hitch_frame","worst_ms"]);w.writerows(perf)
    near=log(final/"NearView");old=log(ev/"Before-NearView")
    def metrics(v):return {a:(float(p),float(k),float(c)) for a,p,k,c in re.findall(r"([a-z-]+): \d+/\d+ rendered corners, P95 ([\d.]+) px, peak ([\d.]+) px, camera ([\d.]+) cm",v)}
    now=metrics(near);was=metrics(old)
    cov=re.search(r"built plots: (\d+), ([\d.]+) m2 / ([\d.]+) m2 = ([\d.]+) percent",log(final/"CitySystems"))
    orbit=re.search(r"Radius ([\d.]+) km, period",log(final/"Orbit"))
    assert cov and orbit
    s=["# Meridian Station 交付验收","",
       f"UE 5.8.4 Windows Development，D3D12。圆轨道半径为 {float(orbit[1]):,.3f} km，空间站固定在主城地面上方 220 km 的基准点。两座生活区在同一块半径 1,948 m 的转盘上，跨区列车在随盘旋转的外侧导轨上行驶。",
       "", "[游戏启动程序](../Installed/Windows/StarProject.exe) · [便携包](../Meridian-Station-Windows-Development.zip) · [全线路图](Meridian-Station-Route.png) · [连续实录](Meridian-Station-Voyage.mp4) · [代表机位](City-views.jpg)",
       "","## 生活区照明与抖动","","住区顶灯、床头灯、湿区和配餐工作灯由玩家所在位置和本站作息调度。庭院有织物遮棚与暖色吊灯，窗边灯朝向阅读位和种植带，夜市工作灯照亮货台，餐桌边保留独立照明。",
       "","| 灯位 | 新灯开启后的平均增益（0–255） | 亮度增加 ≥8 的采样比例 |","|---|---:|---:|"]
    for k in ["court-lanterns","garden-reading","market-awning","terrace-table"]:
        g,p=stats[k];s.append(f"| {k} | {g:.1f} | {p:.1f}% |")
    s+=["","[灯光开关实拍](Living-lighting.jpg) · [12 个机位日志](Final/Lighting/run.log)","","移动构件按观察点校正 GPU 压缩旋转造成的近景误差。有支撑的静止角色保留转盘局部脚位。近处建筑启用查询碰撞，远处建筑仍按实例绘制。窗外行星的相对运动保留。","",
        "| 近景特征 | 改前 P95 px | 交付 P95 px | 交付峰值 px | 相机最大位移 cm |","|---|---:|---:|---:|---:|"]
    features={"garden-cabinet":"窗边养护柜","market-counter":"夜市柜台","seated-reading-light":"坐姿阅读灯"}
    for k,v in now.items():
        s.append(f"| {features.get(k,k)} | {was[k][0] if k in was else '新增机位'} | {v[0]:.3f} | {v[1]:.3f} | {v[2]:.5f} |")
    s+=["","在 1600×900 画面逐帧跟踪室内特征，扣除按角色行走和相机投影计算的预期移动。下表以像素表示剩余的帧间变化。A 区静止测试覆盖一个完整自转周期。","",
        "| 生活区 | 状态 | 有效帧 | P95 px | 峰值 px | 脚底漂移 cm | 相机漂移 cm |","|---|---|---:|---:|---:|---:|---:|"]
    tracks=re.findall(r"Habitat ([12]) (idle|walk): (\d+/\d+) visible samples, P95 ([\d.]+) px, peak ([\d.]+) px, boot ([\d.]+) cm, camera ([\d.]+) cm",log(final/"Stability"))
    assert len(tracks)==4 and int(tracks[0][2].split('/')[0])>=2600
    for zone,state,count,percentile,peak,boot,eye in tracks:
        if state=="walk":
            boot=eye="—"
        s.append(f"| {'A' if zone=='1' else 'B'} | {'站立' if state=='idle' else '步行'} | {count} | {percentile} | {peak} | {boot} | {eye} |")
    s+=["","[近距离逐帧追踪](Final/NearView/run.log) · [完整自转周期与步行](Final/Stability/run.log) · [观察窗实测](Final/Glazing/run.log)","",
       "## 游戏路线与位置恢复","","从初始机库登上自己的船，使用 Q2 导航靠泊。穿过 Dock 01 与收发舱，进入有实时星图的中央站。住宅电梯到 A 区后可使用帘、单人阅读位和公共花园，随后乘 Crossline 到 B 区。市场展示 M-04 地表玄武岩，并通往餐桌露台与在建飞船的两个参观位置。返回时沿 B 站、A 站、住宅电梯和 Dock 01 步行回到自己的泊位。",
       "",f"实录为同一次打包进程内连续采得的 {movie['frames']:,} 帧，{movie['duration_s']:.2f} 秒，平均 {movie['mean_fps']:.1f} fps。测试驾驶员通过游戏键鼠输入和电梯面板完成往返，导航 HUD 隐藏。音轨来自该次游戏的 {movie['audio_hz']} Hz 立体声主混音。",
       "","住宅玩家位置和朝向保存在转盘局部坐标。座位用设施 ID 恢复。运行中的列车存档恢复到所选目的站，车门开启，乘客保留车内局部位置和朝向。观景台恢复在 B 区对应的旋转甲板。",
       "",f"已放置 {int(cov[1]):,} 个互不重叠的建筑与廊架地块。按实际绘制实例的连续屋面投影并扣除檐边，保守计得 {float(cov[2]):,.0f} m²。两片完整生活甲板与固定区等公共面积上界合计 {float(cov[3]):,.0f} m²，覆盖率 **{float(cov[4]):.2f}%**。分子只计每处连续屋面的一次地面投影。","[已建地块逐项数据](Final/CitySystems/built-plots.csv)",
       "","## 实测性能","","RTX 5060 Laptop 8 GB，原生分辨率、D3D12、动态分辨率和 VSync 关闭。每个相同的固定机位预热 90 帧，再连续取 240 帧。P95 使用实际墙钟帧间隔，显存使用 DXGI 的本进程本地段，峰值取各机位 240 帧中最大值。","","| 分辨率 | 机位 | 基线 P95 ms | 交付 P95 ms | 峰值 MiB | 最长帧 ms（序号） |","|---|---|---:|---:|---:|---:|"]
    views={"central-station":"中央抵达大厅","window-park":"公园长窗","night-market":"夜市货摊","assembly-yard":"船坞全景"}
    for h,v,b,n,mem,frame,ms in perf:
        s.append(f"| {h}p | {views[v]} | {b:.2f} | {n:.2f} | {mem:,.1f} | {ms:.2f}（{frame}） |")
    h,v,_,p95,_,frame,ms=max(perf,key=lambda item:item[-1])
    s+=["",f"最长的单帧出现在 {h}p 的{views[v]}，采样序号 {frame}，耗时 {ms:.2f} ms。该机位的 P95 为 {p95:.2f} ms。"]
    s+=["","[1080p 原始采样](Final/Perf-1080/frames.csv) · [1440p 原始采样](Final/Perf-1440/frames.csv) · [改建前 1080p](Before-1080/frames.csv) · [改建前 1440p](Before-1440/frames.csv)","",
       "## 打包版测试","","| 测试 | 结果 |","|---|---|"]
    for sub in ["Orbit","DockArrival","ResidentialLift","Lighting","Glazing","Stability","NearView","CitySystems","Save-Garden","Restart-Garden","Save-Train","Restart-Train","Save-Yard","Restart-Yard","Legacy","Voyage"]:
        t=log(final/sub);match=re.search(r"Test Completed\. Result=\{(\w+)\} Name=\{([^}]+)\}",t)
        assert match and match[1]=="Success",(sub,match)
        s.append(f"| {match[2]} · {sub} | [通过](Final/{sub}/run.log) |")
    s+=["","[基线与坐标](Baseline.md) · [灰模实走](Blockout1/run.log) · [源码与资产入口](../../../Docs/StationCity.md) · [可编辑源码与资产包](../Meridian-Station-Sources.zip) · [交付包 SHA-256](Delivery.json) · [实录时间与章节](Final/Voyage/Recording.json)"]
    (ev/"Acceptance.md").write_text("\n".join(s)+"\n",encoding="utf-8-sig")
if __name__=="__main__":
    map_image()
    if "--map-only" not in sys.argv:report()
