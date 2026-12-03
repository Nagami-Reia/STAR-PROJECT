# STAR-PROJECT · 远星

UE 5.8.4 单人行星勘探游戏。玩家从 Meridian 赤道上的子午港出发，可以在 Meridian、Ferrum、Rime 和 Cinder 实地取证，把四份调查报告交到轨道站档案室。


## 四行星开发版

这个独立工程包含动态轨道、跨行星转移、徒步登船、座舱飞行和护航任务。请在仓库根目录运行 `git lfs pull --include="Playtests/OrbitsAndFlight/**"`，再进入 `Playtests/OrbitsAndFlight`，按下方的[构建步骤](#打开工程与构建)生成 Windows 包。

[测试覆盖](Docs/Overnight/Coverage.md)和[问题清单](Docs/Overnight/Issues.csv)记录了各次构建的实测结果。第 30 版完成了整套回归测试。之后的舱门动作、巡航镜头和远景地形仍待完整复测。记录中的本机录像、存档和构建目录保存在测试机器上。部分复拍脚本还需要独立的输入驱动和测试存档。

## 开始游戏

本轮的行星参数、大气模型、城市制作流程与后续里程碑见[四行星星系制作方案](Docs/FourPlanetSystem.md)。在游戏中按住 **V** 可查看当前位置的大气数据。

按默认设置打包后，运行 `Build/Native/Windows/StarProject.exe`。选择 **Begin survey** 开始调查。按 **Tab** 打开 Field Log，选择想追踪的调查，再按 Enter。

| 操作 | 按键 |
|---|---|
| 徒步移动、观察 | WASD 移动，鼠标转身。F1 切换第一、第三人称，按住 C 移动鼠标可自由环视 |
| 飞行姿态 | W 压机头，S 拉机头，A / D 连续向左或向右滚转，Q / E 控制偏航 |
| 油门与制动 | Shift 增加油门并进入加力，Ctrl 退出加力并收油，X 施加反向制动力 |
| 飞行辅助 | Z 切换角速度阻尼。飞船收油后仍受引力及当地空气阻力影响 |
| 任务手册、选择追踪任务 | Tab，上下方向键、Enter |
| 子午港飞行练习航线 | 在 01 或 02 停机坪登船后按 B，再按一次退出 |
| 登船、接地后离船 | 面向行进方向走上或走下右舷楼梯。到舱门、驾驶座旁单击 F，由角色完成操作 |
| 打开导航簿、关闭导航簿 | N、Esc |
| 投掷地质探针、记录当前位置 | 徒步按 R 投掷，驾驶时 R 扫描地物。M 标记坐标 |
| 低速精调 | 按住 Alt，配合 WASD 平移，配合 Ctrl 向下推 |
| 手动存档、继续最近存档 | F5、F9 |
| 在快线车门处乘车、在站台召车 | F |
| 乘快线时快进到站 | Enter |
| 查看环境仪表 | 按住 V |
| 地质交易所领取矿点坐标、岩芯场登记样品 | 步行到柜台前按 F |
| 岩芯柜放气、重新加压 | 在同一柜台旁按 G，再按一次切换 |
| 步行跳跃、驾驶上升 | 空格 |
| 步行、跑步 | WASD 步行，按住任一 Shift 键跑步 |
| 起落架、泊位 | G 手动收放起落架。在空间站泊位按 F 对接，坐在驾驶座按 B 解缆 |

进入游戏后，左下角的字卡交代地点和当地时间，随后画面上方给出当前任务，金色菱形从任务文字飞到要去的地方。路标下方是距离，目标在视野外时贴在屏幕边缘并用箭头指向它。登船时路标依次带到舷梯、舱门和驾驶座。画面下方只显示此刻能按的键。步骤完成时会提示新任务，长时间没有接近目标也会重新显示。按 Tab 可以随时查看全部任务。

坐进驾驶座后，左上角列出油门（THR）、表速（IAS）、地速（SPD）、马赫数（MACH）、离地高度（ALT）和升降速度（VS）。起落架、制动、低速精调只在使用时出现。按住 V 追加气压、气温、风速等读数。下沉过快时 VS 变红。

人物从子午港的中央停机坪出发。向东步行约 74 米到快线站台，爬上站台中央的阶梯，在车门处按 F 前往市民广场。列车单程约 100 秒，到站后从车门走回站台。想先练习驾驶，走到飞船右舷，沿梯登上平台，按 F 扳动把手。穿过舱口，按 F 关门后走到驾驶座旁，按 F 坐下，再按 B 选定练习航线。按空格升空，确认离地后按 G 收起起落架，再加油门。经过两座测线门后飞往 02 坪。机鼻控制推力方向，带短翼的圆圈指示实际飞行方向。进近时按 G 放下起落架，用 X 制动、Alt 配合 WASD 对正停机位，再用 Alt + Ctrl 缓降。

按 N 可以选择市民广场或 19 个停机坪，也可输入十进制经纬度（北、东为正）绘制地表目标。按 R 扫描 1.5 km 内的地物；按 M 记录当前位置，包括飞行高度。在导航簿中选中记录即可重命名或再次导航。

到市民广场下车后，从站台中心向东约 38 m、向北约 25 m 可找到 **Geological Exchange**。步行到柜台前按 F 接受约 6.3 km 外的 **Quarry 04** 委托。抵达岩芯场后离船，寻找筒仓边的露头。对准岩面按 F 并保持瞄准，读数完成后前往柜台领取岩芯。回到交易所，把岩芯上的裂纹与现场观察对照，提交报告。第一份归档的报告把探针搜索半径从 80 米提升至 220 米。仪表的 ALT 以起落架下的支撑面为零。

正常游戏每 30 秒自动保存。在导航簿点击 Save and quit 可立即保存并退出，下一次启动自动继续。存档交替写入两个槽位，最近的槽位损坏时尝试另一个。已着陆的位置在读档时重新检查地形和可站立表面。存档会记录车厢内的位置、登船梯进度、舱门开度和入座动作。`Preview/index.html` 可以离线打开，是最早的光滑测试球原型。

入座后登船梯折入舱底。按 F1 可以在船后观察起落架、船尾主喷口和船腹升力喷口。放下起落架并停稳后，按 F 起身，登船梯会展开。到舱门旁按 F，走上外侧平台，面向梯脚走回地面。

## 打开工程与构建

1. 安装 Git LFS，按本页开头的命令取回本工程资源。后续命令均在本目录运行。
2. 准备 Windows 版 UE 5.8.4、Visual Studio 2022 C++ Build Tools、Windows SDK 和 .NET Framework 4.8 SDK。
3. 在项目目录运行 `.\BuildEditor.ps1 -EngineRoot '你的 UE_5.8 目录'`。用对应的 Unreal Editor 打开根目录的 `StarProject.uproject`，默认关卡为 `/Game/Survey/SurveySystem`。
4. 运行 `.\PackageWindows.ps1 -EngineRoot '你的 UE_5.8 目录'` 生成 Windows Development 包。使用 `-ArchiveDirectory "$PWD/Build/SurveyFlight"` 可指定本轮试玩包目录。脚本在 Build 下创建临时工程入口，通过目录联接读取源码和资产。
5. 在 UE 自动化测试窗口运行 `StarProject` 分组，或启动 Development 游戏时传入 `-ExecCmds="Automation RunTests StarProject." -TestExit="Automation Test Queue Empty"`。

跨进程读档验证可运行 `Tools/TestCheckpointRestart.ps1`。它依次在港口、野外和高空执行保存退出与重新启动，使用独立测试槽位。

## 场景制作起点

在 World Outliner 中展开 **System**，可选择恒星、行星和远景星空。**Survey Sites** 下的 Equatorial Landing、Ridge Crest、Impact Basin 是着陆区、山脊和盆地的编辑定位点。星体之间的距离约 24,000 km，恒星半径约 1,260 km。光球使用带表面变化和边缘变暗的自发光材质，方向光按恒星位置照射行星；该关卡采用固定光照方向。

行星六个面各分为 36 块。近处使用细网格，远处使用粗网格，切换距离带回差。两级网格的边界顶点一致，物理查询始终使用细网格。地表材质由海拔、坡度及程序纹理决定。已保存的材质和关卡位于 `Content/Survey`，UE Python 资产创建脚本在 `Tools`。

子午港沿赤道谷地展开。中央尖塔周围聚集退台高楼，中圈逐步降低，外围工坊与住宅顺着冲积缓坡散布。独立空港设 3 个轻型、16 个大型停机位，以及四个卫星指廊、塔台和维修机库。快线沿霜原进入主城，站旁是公共穹顶和总部尖塔。在 World Outliner 中选择 **Survey Sites → Meridian Port** 可定位据点。建筑布局在 `Source/StarProject/SurveyPort.cpp` 中编辑，`Tools/BuildSurveyPort.py` 用于设置材质、关卡位置和地标。离开港区可进入碎石带。山脊沿坡分布层状岩台，撞击盆地边缘分布抛射岩块，盆底可见干裂纹理。着陆区留有飞船起降和人物通行空间。在 World Outliner 的 **System → Surface geology** 中可定位岩石实例，六种岩石网格及其材质位于 `Content/Survey/Geology`。

若要重做岩石资产，先在 Blender 中运行 `Tools/CreateRockMeshes.py`，再在完整的 Unreal Editor 中运行 `Tools/CreateGeologyAssets.py` 导入模型并生成三级细节模型与材质。重建基础关卡后，运行 `Tools/PlaceSurveyGeology.py` 恢复岩石分布。直接打开仓库中的关卡即可试玩。

## 更新0.4.0

在原有基础上扩充该行星（#1）半径至约1500km，主城区白模面积约54km^2。空港扩大并远离主城区约15.04km。

## 更新0.5.0

优化行星主城材质，添加简易导航系统以及存档功能

## 注意 Reminder
该项目由CODEX（CHATGPT 6.2Astra）主导，请注意分辨
This project is currently dominated by CODEX (CHATGPT 6.2 Astra). Please pay attention
