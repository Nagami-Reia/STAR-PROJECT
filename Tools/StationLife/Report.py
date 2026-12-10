"""Build the comparison sheets, room index and timing tables from the native runs."""
from pathlib import Path
import csv
import statistics
import re
from collections import defaultdict
from PIL import Image, ImageDraw, ImageFont

root=Path(__file__).resolve().parents[2]
ev=root/"Build/StationLife/Evidence"
art=root/"ArtSource/OrbitalStation/Residence"
views=("quarters","mess","concourse","open-deck","window-lounge","dense-berths","main-dining","oblique-windows")
names=("Crew quarters","Mess","Central concourse","Open deck","Window lounge","Berth gallery","Main dining room","Oblique window bands")
font=lambda size,heavy=False:ImageFont.truetype("C:/Windows/Fonts/arialbd.ttf" if heavy else "C:/Windows/Fonts/arial.ttf",size)
def write_csv(name,fields,rows):
    with (ev/name).open("w",encoding="utf-8-sig",newline="") as f:
        w=csv.writer(f);w.writerow(fields);w.writerows(rows)

program=[]
for line in (root/"Source/StarProject/StationLifeDeck.inl").read_text().splitlines():
    m=re.fullmatch(r"RESIDENCE_BAY\((-?\d+), (.*)\)",line)
    if m:program.append((int(m[1]),m[2].split(", ")))
rows=[]
for i,types in program:
    for k,role in enumerate(types):
        z=k//2+1;side=1 if k%2 else -1
        bunks=role in {"Short","Long"};wc=i==0 or role not in {"Plant","Stores","Tea"}
        seats=(1 if z==1 else 2) if i==0 and side==1 else (i+22+(side>0)+z)%3
        rows.append([f"{'AB'[z-1]}{i+22:02d}{'EW'[side<0]}",role,i*3+(z-1)*180,side*85,int(bunks)*2,int(wc),
                     "yes",seats,role in {"Galley","Tea","Dining"},role=="Clinic" or (i==0 and side==1)])
write_csv("Rooms.csv",["address","role","wheel_deg","axial_m","berths","WC_and_shower","water","window_seats","meal_line","medical"],rows)
roles={
    "Long":("长","长期卧铺","#86b8aa"), "Short":("短","轮班卧铺","#b4c6a8"),
    "Tea":("茶","茶水间","#dfba82"), "Galley":("厨","轮班厨房","#e8a04e"),
    "Dining":("餐","公共餐厅","#c7ad86"), "Lounge":("休","休闲观景","#8eb7cb"),
    "Fitness":("健","内侧健身","#b3a5c4"), "Plant":("水","净水维护","#839a9e"),
    "Clinic":("医","医务舱","#cd9387"), "Stores":("储","补给储藏","#a9a28d")}
zh=lambda size,heavy=False: ImageFont.truetype("C:/Windows/Fonts/msyhbd.ttc" if heavy else "C:/Windows/Fonts/msyh.ttc",size)
map_sheet=Image.new("RGB",(2190,1132),"#11272e")
deck=ImageDraw.Draw(map_sheet)
deck.rectangle((34,40,42,123),fill="#e4ac67")
deck.text((68,31),"Meridian Station   生活区舱段图",font=zh(49,True),fill="#edf2e8")
deck.text((70,108),"每个半盘有 43 个弧段，每段分为东西两侧。房号由分区、弧段号与侧别组成，例如 A22E。",font=zh(24),fill="#bad0c8")
for k,(title,note) in enumerate([
        ("A 区   长期居住","A22E  从电梯经个人储物、盥洗间、双人卧铺，到安静观景位。"),
        ("B 区   公共生活","B22E  从电梯经补货、冷藏、洗手、取餐、餐桌和还盘口，到公共观景位。")]):
    y=177+k*310
    deck.rectangle((35,y,2154,y+285),fill="#19343a")
    deck.text((66,y+14),title,font=zh(35,True),fill="#e9efe5")
    for i,(_,types) in enumerate(program):
        x=171+i*45
        deck.text((x+20,y+92),f"{i+1:02}",font=font(20,i==21),anchor="mm",fill="#f2c386" if i==21 else "#bfd3cd")
        for side in range(2):
            glyph,_,tint=roles[types[k*2+side]]
            top=y+113+side*49
            deck.rounded_rectangle((x,top,x+40,top+42),radius=4,fill=tint)
            deck.text((x+20,top+20),glyph,font=zh(23,True),anchor="mm",fill="#10292d")
        if i==21:deck.rectangle((x-2,y+110,x+42,y+208),outline="#ffda99",width=3)
    for j,label in enumerate(("W 西侧","E 东侧")):deck.text((66,y+119+j*49),label,font=zh(23,True),fill="#dce9df")
    deck.text((68,y+229),note,font=zh(24),fill="#e9c492")
deck.text((57,814),"舱段用途",font=zh(30,True),fill="#e8efe4")
for i,(glyph,meaning,tint) in enumerate(roles.values()):
    x=58+(i%5)*423;y=881+(i//5)*64
    deck.rounded_rectangle((x,y,x+43,y+42),radius=4,fill=tint)
    deck.text((x+21,y+20),glyph,font=zh(23,True),anchor="mm",fill="#122a2d")
    deck.text((x+59,y+3),meaning,font=zh(23),fill="#e7efe6")
deck.line((57,1029,2134,1029),fill="#416064",width=2)
deck.text((57,1054),"返回 Dock 01  沿房号走回 22 段，前往东侧住宅电梯。每个房号都有饮水点，现场标牌指向最近的盥洗间。",font=zh(25),fill="#bbd0c7")
map_sheet.save(ev/"Residence-map.png")

def sample(path):
    groups=defaultdict(list)
    with path.open(encoding="utf-8-sig") as f:
        for row in csv.DictReader(f):groups[row["view"]].append(row);groups["All views"].append(row)
    return groups
def metrics(records):
    def val(k):return [float(x[k]) for x in records]
    w=val("wall_ms")
    return [len(w),round(statistics.median(w),2),round(statistics.quantiles(w,n=100,method="inclusive")[94],2),
            round(statistics.median(val("gpu_ms")),2),round(max(val("local_mib")),2),round(statistics.median(val("draws")))]

results=[];table=[]
def complete_set(prefix):
    return all((ev/f"{prefix}{stage}-{res}/frames.csv").is_file() for stage in ("Before","After") for res in ("1080","1440"))

prefix=next((p for p in ("PairedFinal-","Paired-") if complete_set(p)),"")
paired=bool(prefix)
for res in ("1080","1440"):
    before=sample(ev/f"{prefix}Before-{res}/frames.csv");after=sample(ev/f"{prefix}After-{res}/frames.csv")
    for label in (*views,"All views"):
        b=metrics(before[label]);a=metrics(after[label])
        assert b[0]==a[0]==(1920 if label=="All views" else 240)
        results.append([res,label,*b,*a]);table.append([res,label,b[1],a[1],b[2],a[2],b[4],a[4]])
    for start in (0,4):
        sheet=Image.new("RGB",(1456,4*358+86),"#122329");draw=ImageDraw.Draw(sheet)
        draw.text((24,16),f"Meridian Station   /   {res}p",font=font(30,True),fill="#e0e7de")
        draw.text((185,60),"Before",font=font(19,True),fill="#b7c9c4");draw.text((817,60),"After",font=font(19,True),fill="#e3b56e")
        for j in range(4):
            ix=start+j;v=views[ix];y=86+j*358
            draw.text((23,y+22),names[ix].replace(" ","\n",1),font=font(19,True),fill="#c9d6cf")
            for col,stage in enumerate(("Before","After")):
                pic=Image.open(ev/f"{prefix}{stage}-{res}/{v}.jpg").convert("RGB")
                src=pic.copy();src.thumbnail((608,342),Image.Resampling.LANCZOS)
                sheet.paste(src,(185+col*632,y))
        sheet.save(ev/f"Compare-{res}-{start//4+1}.jpg",quality=94,optimize=True)
headers=["samples","p50_ms","p95_ms","gpu_p50_ms","peak_local_MiB","median_draws"]
write_csv("Performance.csv",["height","view",*["before_"+x for x in headers],*["after_"+x for x in headers]],results)
with (ev/"Performance.md").open("w",encoding="utf-8") as f:
    f.write("# Meridian Station 帧时间与显存\n\nRTX 5060 Laptop 8 GB，Windows Development、D3D12、Epic、100% 渲染比例，关闭垂直同步和动态分辨率。每个机位先运行 90 帧，再采样 240 帧。截图读回在采样窗口外。帧时间为真实墙钟时间，显存为当前游戏进程的 DXGI 本地段用量。性能采样沿用基线的 UE benchmark 模式，此模式停用音频。带空间音效的连续路线另以游戏混音器实录。\n\n")
    if paired:f.write("表中每个分辨率先运行旧包，接着运行交付包。每次启动前的进程快照和逐帧数据位于对应的 Paired 目录。开工当天另记录的原始基线和图片保存在 Before 目录，当时另一个游戏实例在运行。\n\n")
    f.write("| 分辨率 | 机位 | 改建前 P50 ms | 改建后 P50 ms | 前 P95 ms | 后 P95 ms | 前峰值 MiB | 后峰值 MiB |\n|---|---|---:|---:|---:|---:|---:|---:|\n")
    for row in table:f.write("| "+" | ".join(map(str,row))+" |\n")
