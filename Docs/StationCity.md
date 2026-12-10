# Meridian Station 公共交通与生活空间

从机库驾驶飞船前往 Q2（Meridian Station）。在 Dock 01 停稳，离开驾驶座，经舷梯下到甲板。按甲板行人线穿过门架，进入气闸后按 **F** 增压。内门开后沿连接廊走到收发舱，按 Central Station 指示进入中央抵达大厅。回程在气闸内按 **G** 降压。

主轴上的两个泊位支持左舷手动对接和长按 **N** 自动对接。锁定后从舱门经接桥进入窗廊，沿青蓝色的 01 线或琥珀色的 02 线走到换乘大厅，搭乘 Lift 01 往返生活区。回到主轴时在轿厢内选 **4 / Axial hub**。[飞行与对接操作](../README.md)

两条窗廊从大厅外墙到对接面各长 75 米，伸缩接桥另计。每侧 9 扇斜角窗，间距 8 米。大厅朝向两条窗廊间隙的一面设有一整块 16.3 米宽的全景窗。侧窗和全景窗都使用独立的透明承压玻璃，视线可以穿过，玩家和飞船会被挡住。舱壁与窗框共用[复合金属材质](../Tools/CreateBerthMaterials.py)。

| 地点 | 游玩方式 |
|---|---|
| Central Station · 中央抵达大厅 | 在公共星图前按 F 切换天体，查看距 Meridian 的实时距离。近处的平面图标出当前位置、步行和换乘关系。 |
| Lantern Court · A 区住宅庭院 | 返回收发舱旁的 Lift 01，进轿厢用后墙面板选 A。22 东区设茶水、共用餐桌、洗手间、私人储物、隐私帘和可独立开关的床头灯。 |
| Glass Garden · 窗边公园 | 沿窗带走向种植区，靠近单人位按 F 入座。鼠标环顾，再按 F 从座位边起身。 |
| Crossline · 跨区列车 | 走进 A 站台，在呼车牌前按 F。等两侧车门打开，步行上车。客室面板可以提前发车。列车随生活盘转动，沿外侧约 6.12 km 的弧形导轨驶向另一半盘，单程行驶 58 秒。 |
| Kiln Market · B 区夜市 | 从 B 站依次经过收货、分拣、M-04 玄武岩展台、维修和热餐。货物箱签与 Dock 01 的批次相同。窗边餐桌能望见船坞。 |
| Keel Yard · 总装船坞 | 沿公共参观廊进入全景支廊，再到末端观察 MYS-04 的未封闭中段、龙骨、悬吊构件和工作平台。按 Return / Kiln Market 标识回到 B 站，乘车回 A 站，再乘 Lift 01 回 Dock 01。 |

空间站中轴固定在主城上方 220 km。生活区、窗、站台和参观廊共用半径 1,948 m 的转盘坐标。车内步行和视角使用车厢局部坐标。F5 保存、F9 读档，F8 切换导航 HUD。运行中保存的列车在目的站开门恢复，保留乘客在车内的位置和朝向。已就座的玩家用设施 ID 恢复到原位。

## 可编辑入口

| 工作项 | 位置 |
|---|---|
| 固定轨道点、转盘时序和近景渲染 | [SurveyOrbitalStation.cpp](../Source/StarProject/SurveyOrbitalStation.cpp)、[HabitatRotorMesh.cpp](../Source/StarProject/HabitatRotorMesh.cpp) |
| 气闸、主轴换乘大厅、舱门与接桥 | [MeridianBerthGeometry.inl](../Source/StarProject/MeridianBerthGeometry.inl)、[StationBerths.cpp](../Source/StarProject/StationBerths.cpp) |
| 对接基准、操纵和驾驶舱引导 | [MeridianBerth.h](../Source/StarProject/MeridianBerth.h)、[StationPortPilot.cpp](../Source/StarProject/StationPortPilot.cpp)、[StationPortHUD.cpp](../Source/StarProject/StationPortHUD.cpp) |
| 步行、支撑判定、电梯和列车交接 | [SurveyMode.cpp](../Source/StarProject/SurveyMode.cpp)、[StationLiftPanel.cpp](../Source/StarProject/StationLiftPanel.cpp)、[CrosslinePassenger.cpp](../Source/StarProject/CrosslinePassenger.cpp) |
| 舱体、星图、列车、船坞与灯光 | [MeridianCityGeometry.inl](../Source/StarProject/MeridianCityGeometry.inl)、[MeridianCity.h](../Source/StarProject/MeridianCity.h)、[StationCity.cpp](../Source/StarProject/StationCity.cpp) |
| 住宅照明、住宅与街区布局 | [StationTransferLift.cpp](../Source/StarProject/StationTransferLift.cpp)、[StationLifePlan.cpp](../Source/StarProject/StationLifePlan.cpp)、[StationCityDistricts.cpp](../Source/StarProject/StationCityDistricts.cpp) |
| 街区、绿植、展品与声音 | [Blender 源脚本](../Tools/StationCity/Author.py)、[音频源脚本](../Tools/StationCity/Sound.py)、[FBX 和 WAV](../ArtSource/OrbitalStation/City)、[UE 资产](../Content/Survey/OrbitalStation/City) |
| 原住宅家具与材质 | [可编辑源](../ArtSource/OrbitalStation/Residence)、[UE 资产](../Content/Survey/OrbitalStation/Residence) |
| 位置与互动状态 | [SurveyJournal.h](../Source/StarProject/SurveyJournal.h)、[SurveyNavigation.cpp](../Source/StarProject/SurveyNavigation.cpp)、[StationLifeState.h](../Source/StarProject/StationLifeState.h) |

## 打包版复查

使用项目匹配的 UE 5.8.4。Blender 运行 Author.py 后可在编辑器中运行 [Import.py](../Tools/StationCity/Import.py) 重导城市 FBX 与环境音。Windows Development 游戏默认地图为 SurveySystem。

~~~powershell
$game = (Resolve-Path 'Build/StationPassages/Final/Windows/StarProject.exe').Path
./Tools/StationCity/Validate.ps1 -Game $game -OutputDir 'Build/StationCity/Recheck' -Group Functional
./Tools/StationCity/Validate.ps1 -Game $game -OutputDir 'Build/StationCity/Recheck' -Group Perf
./Tools/StationCity/Validate.ps1 -Game $game -OutputDir 'Build/StationCity/Recheck' -Group Film
~~~

功能回归包含两个泊位的往返步行、窗廊碰撞、住宅整圈画面追踪、窗边坐姿、固定区与旋转区换乘、错过班车和三种独立进程存档恢复。性能采样在关闭影片录制的进程运行。实录和游戏主混音来自同一次正常抵达与返程。
