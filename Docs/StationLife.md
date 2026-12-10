# Meridian Station 生活区

从 Dock 01 门架进入气闸，站在两道门之间按 **F** 增压，等内门开启后穿过连接廊进入收发舱。返程按 **G** 降压。若近侧门关闭，在门外按 **F** 呼叫。墙面压力表会显示均压进度。

住宅电梯在收发舱西侧，包裹格和制服柜在东侧。门侧的琥珀色呼叫板用 **F** 操作。走进轿厢，面向后壁按 **F**，按 **1 / 2 / 3 / 4** 可分别到达 Dock 01、A 区、B 区或主轴对接大厅。

| 地点 | 现场路线 |
|---|---|
| A22E 长住区 | 电梯左侧是个人储物和盥洗区。淋浴隔间有独立滑门和水阀。卧铺在右侧，阅读位靠外窗。 |
| B22E 公共餐区 | 沿服务台从补货、冷藏依序走到洗手、取盘、取餐和饮水点。到餐桌入座后按 **E** 用餐，把餐盘送至 **07 RETURN TRAYS**。 |
| 两区观景廊 | 单座用于阅读，双座用于交谈，开敞段可以站在窗前。入座后可用鼠标转头，按 **F** 回到座旁通道。 |
| 回程 | 沿舱号返回 **22 EAST**。西侧乘客从 22 号中央通道穿至东侧，搭乘 **LIFT 01** 返回收发舱。 |

**F** 操作手边设施。阅读灯和隐私帘各自对应一个铺位。**F5** 存档，**F9** 读档，**F8** 切换导航 HUD。现场标识、手边提示和电梯选层面板在隐藏导航 HUD 后依然可用。

## 房号与作息

房号由半盘 A 或 B、沿弧排列的 01 至 43 号和轴向的 W 或 E 组成。每个半盘有 86 个地址。每个地址都有饮水点和标有最近卫生间房号的导向牌。A 区以长住卧铺为主，B 区设主餐厅、公共休息室、短住铺位和内侧健身区。收发舱的 W-17 包裹、服务侧储藏柜、净水机和回收箱构成一条滤芯补给路线。[舱段配置](../Source/StarProject/StationLifeDeck.inl)

站内时间每经过一秒前进十六秒。早餐为 06:00–09:00，午餐为 11:00–14:00，晚餐为 17:00–20:00。每餐结束后收盘 25 分钟，再清洗 30 分钟。22:00–06:00 为安静时段，非热餐时段可领取冷餐。阅读灯单独控制。中央轮毂固定在主城上方 220 公里，生活盘的转速由 1,948 米半径和 9.81 米每二次方秒的甲板重力决定，转一圈约 88.54 秒。

住宅入口的暖色灯带和观景廊内侧的冷白灯带会在安静时段调暗，窗边的环形灯和床头阅读灯保留各自的控制。庭院用悬灯照亮茶桌和过道，公园与夜市露台另有低位灯和桌旁灯。

## 源码和资产

房号配置同时用于布置家具、灯具、实体标识和设施交互。床头、湿区、餐台、诊疗灯、住宅入口灯和窗边长廊的阅读灯按所在舱段的局部坐标安装，共用 48 个矩形灯组件。转盘外壳和玻璃在渲染时校正 GPU 压缩轴在观察者附近的误差。街区每两个舱段共用一个局部原点。角色站稳后按转盘局部坐标跟随甲板，长帧中分步检查移动和脚下接触。[布局](../Source/StarProject/StationLifePlan.cpp) · [站内灯具](../Source/StarProject/StationTransferLift.cpp) · [转盘渲染](../Source/StarProject/HabitatRotorMesh.cpp)

转盘地面每 0.5° 铺一块平板。步行时先检查脚下的实际碰撞面，再在转盘局部坐标里计算平板的精确高度。灯具优先保留能照到玩家的光源，已有灯具享有 2 米的切换缓冲。

交互状态以房号和设施 ID 保存。存档记录乘客所在的参照系、占用的座位、帘子、阅读灯、餐盘、滤芯和站内时钟。没有生活区状态的旧存档使用中午、空手和默认开启的床头灯。[设施实例与提示](../Source/StarProject/StationResidence.cpp) · [设施操作](../Source/StarProject/StationResidenceUse.cpp) · [空间音源](../Source/StarProject/StationResidenceAudio.cpp) · [玩家操作](../Source/StarProject/StationFittingControls.cpp) · [存档结构](../Source/StarProject/StationLifeState.h)

家具和碰撞体可用 Blender 后台脚本重建。材质图集、设备循环音和舱段图由独立脚本生成，再由完整的 UE 5.8.4 编辑器导入。原始 FBX、PNG、WAV 和 Unreal 资产均随工作区提供。[Blender 模型](../Tools/StationLife/Model.py) · [材质、地图与声音](../Tools/StationLife/Finishes.py) · [UE 导入](../Tools/StationLife/Import.py) · [美术源文件](../ArtSource/OrbitalStation/Residence) · [游戏资产](../Content/Survey/OrbitalStation/Residence)

## 在 Windows 包中复测

从仓库根目录运行下面的 PowerShell 命令。照明检查会保存同一机位的开灯和关灯画面。稳定性检查会用一整圈的实际画面追踪床头灯，并单独追踪洗手池和手边提示。

```powershell
$game = (Resolve-Path 'Build/StationPassages/Final/Windows/StarProject.exe').Path
./Tools/StationLife/Run.ps1 -Game $game -Case HabitatLighting -OutputDir Build/StationLife/Recheck/Lights -SimFps 30
./Tools/StationLife/Run.ps1 -Game $game -Case HabitatStability -OutputDir Build/StationLife/Recheck/Rotation -Width 1600 -Height 900 -SimFps 30 -Extra @('-HabitatCycle', '-HabitatTrack')
./Tools/StationLife/Run.ps1 -Game $game -Case HabitatNearView -OutputDir Build/StationLife/Recheck/Near15 -Width 1280 -Height 720 -SimFps 15 -Extra @('-HabitatTrack')
./Tools/StationLife/Run.ps1 -Game $game -Case HabitatStability -OutputDir Build/StationLife/Recheck/Walk18 -Width 1280 -Height 720 -SimFps 18
```

连续游玩检查使用游戏时钟、实际音频输出设备和每帧的渲染时间戳，输出实机画面、立体声与经过的舱段。录像从收发舱开始，可在同一包中通过 DockArrival 的 HabitatVisit 选项另行复测下船进站。

```powershell
./Tools/StationLife/Run.ps1 -Game $game -Case StationLifeWalk -OutputDir Build/StationLife/Recheck/Walk -Width 1280 -Height 720 -SimFps 24 -Extra @('-StationLifeFilm')
./Tools/StationLife/Run.ps1 -Game $game -Case DockArrival -OutputDir Build/StationLife/Recheck/Port -SimFps 30 -Extra @('-HabitatVisit')
```
