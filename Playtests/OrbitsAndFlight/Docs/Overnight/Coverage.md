# 晨间验收范围

## 第 30 版

[两页中文报告](晨间报告.pdf) · [本地清理记录](../../Build/OvernightWork/Logs/Air30CleanupTotal.json)

[完整航程与护航](../../Build/Overnight/30-Homebound/MorningFlight.mp4) · [39 秒护航](../../Build/Overnight/30-Homebound/AirCover.mp4) · [慢放](../../Build/Overnight/30-Homebound/Countermeasures.mp4)

[启动 Windows 客户端](../../Build/Overnight/30-Homebound/Windows/StarProject.exe) · [手动驾驶](../../Build/Overnight/30-Homebound/ManualFlight.mp4) · [四个视角登机](../../Build/Overnight/30-Homebound/Boarding.mp4) · [实机画面对照](Comparisons.md) · [座舱与界面](Interface.md)

长片共 10 分 57 秒，1280 × 720，60 fps，带游戏原声。00:00 在 Meridian 的机场服务区步行，03:54 进入巡航，06:28 接近 Ferrum，10:13 在 Redbank 接地，10:17 开始护航，10:52 出现结算。[航程时间与原始帧](../../Build/Evidence/Air30Journey/Review/route-landmarks.json)

在地表停机坪依次按 F2、3、Enter 进入 **Air Cover**。F1 切换座舱和追尾视角，Q 查看机翼，G 接管飞行。任务包含三次拦截，成功后承运机报告六人平安。机炮、主动雷达弹、红外弹、箔条和热诱弹都有独立的游戏表现。敌机沿编排的航线接战，命中由简化的游戏规则判定。

[手动驾驶记录](../../Build/Evidence/Air30Manual/controls.json)包括爬升、两个方向的转弯、收放起落架和改平。座舱里的指针和地平仪随飞行状态改变。[画面和飞行记录对照](../../Build/Evidence/Air30Manual/Review/instrument-audit.json)

## 客户端与存档

[完整测试记录](../../Build/Evidence/Air30Suite/Report/index.json)列出项目套件全部 74 项。65 项通过，9 项带警告通过，失败和未运行均为零。14 条警告中，13 条涉及两个静态物体之间的物理约束，1 条来自碰撞测试读取临时存档。碰撞后的状态恢复断言通过。

[新档](../../Build/Evidence/Air30Clean/result.json)的三项检查与[旧档副本](../../Build/Evidence/Air30Copied/result.json)的六项检查全部通过。旧任务和已调查地点保留，存档版本、时钟与重启进度正确。测试使用独立目录。[另一次护航](../../Build/Evidence/Air30Restart/result.json)验证了失败后重试、飞行中重启和结算后重启。

## 轨道与航行

| 项目 | 已有记录 | 验收边界 |
| --- | --- | --- |
| 四颗行星与恒星 | [星历参数和两套积分的误差](../../Tools/Ephemeris/data/Validation.json)、[60 年稳定性](../../Tools/Ephemeris/data/Stability.json) | 全年以三小时为对照间隔。游戏采用半小时间隔的双精度星历。GMAT 与独立积分全年最大位置差为 1.5431 km，出现在 Rime。 |
| 轨道站、食与近遇 | [食事件表](../../Tools/Ephemeris/data/Eclipses.csv)、[近遇表](../../Tools/Ephemeris/data/CloseApproaches.csv)、[驾驶舱观测](../../Build/Evidence/OvernightTransitEclipse/Eclipse.mp4) | 30 天空间站传播包含扁率及其他天体的引力。驾驶舱实拍覆盖一次食。第 30 版另有[预报食甚时的站内画面](../../Build/Evidence/Air30Station/station-during-predicted-umbra.png)。 |
| 跨星球航行 | [十二条实机转移](../../Build/Evidence/OvernightTransitSystem)、[六个历元的独立计算](../../Tools/Ephemeris/check_transfers.py) | 实机十二条航段耗时 175–214 秒。 |
| 模拟一小时并重载 | [停泊](../../Build/Evidence/Air30Park/result.json)、[真空轨道](../../Build/Evidence/Air30Coast/result.json)、[空间站](../../Build/Evidence/Air30Station/result.json) | 第 30 版三组均通过。停泊期间位移为零，重启偏移 0.103 mm。轨道位置与独立积分相差 0.722 mm。站内人员相对舱体位移为 0.000 mm。 |

## 世界、物理与任务

| 范围 | 已完成或实测的部分 | 剩余验收 |
| --- | --- | --- |
| 地形、建筑和材料 | [七类商业作品对照](Comparisons.md)。机场与市区设有邮局、维修铺和拱廊，野外部署原创建模的碎屑与地层。 | 四地各三处只靠物件讲述的场景、所有表面在三种尺度的风化、重复模块逐街排查。 |
| 角色与道具 | 工作人员搬运邮盘、推车和维修。追踪舱内双足支撑、相机碰撞和装卸口交接。 | 所有人物、衣物、手部与道具在每项工作全过程的接触检查。 |
| 功能与动力学 | [物理审计及推导](PhysicsAudit.md)。燃料和重心、推力和地效、真空声学、尘粒、气闸、散热器、车厢载荷、滑动接触均有针对性检查。 | 完整失速与持续尾旋包线、结构载荷和人体反应、所有松散物体的不同重力工况。 |
| 飞行器 | Tern、Wisp、Bale 有原创参考板和 Blender 源件。三机九张正交轮廓达到 0.95；Tern 具有独立座舱、舱盖和起落架。 | 敌方四职种、王牌、地面单位、独立损坏模型、每个舱段内部及损伤状态的全视角比对。 |
| 委托 | 原有四项调查，以及铁路、救援、冷链、探测和轨道站供电。民用编队支持僚机指令、难度、重试与任务记录。 | 武装承包商主线、跨五个场景的完整战役、由真实天象开启的最终交战。 |
| 空战 | 空中护航包括三次拦截、机炮、两种导弹、箔条和热诱弹。挂架随库存变化，可在座舱、机尾和翼侧观察发射。 | 自主敌机、分部件损伤、地面目标、自由配置对阵、大规模空战。 |
| 性能 | 实际护航和 Meridian 街面使用独立的 1080p 跑测。较早版本还测过 16 架民用机编队。 | 16 架飞机与 20 枚导弹同时在场的基准。 |

## 实机性能与回放

RTX 5060 Laptop，1920 × 1080，渲染比例 100%，关闭动态分辨率与垂直同步。客户端分别跑了街面和护航，计时段没有录制视频。

| 场景 | 帧数 | 帧时 P95 | GPU P95 | 最长一帧 | 进程专用显存峰值 |
| --- | ---: | ---: | ---: | ---: | ---: |
| [Meridian 街面](../../Build/Evidence/Air30Street/frame-times.json) | 1,166 | 12.46 ms | 10.88 ms | 30.49 ms | 1,349 MiB |
| [三段护航](../../Build/Evidence/Air30Battle/frame-times.json) | 3,344 | 9.98 ms | 8.41 ms | 55.26 ms | 1,388 MiB |

录屏和切换场景时还有停顿。长片帧间隔 P95 为 16.48 ms，最长 399.91 ms。原始画面为 47,920 帧，按时间输出为 39,443 帧，其中 595 个位置重复前一帧。[视频解码和时间核对](../../Build/Evidence/Air30Journey/Review/decoded-films.json)

登机短片按四次录像的第一步对齐，左右两侧和第一人称可以同时回看。慢放短片截取两个片段，各放慢三倍。[逐帧画面对照](../../Build/Evidence/Air30Journey/Review/replay-views.json)覆盖四视角短片的 2,740 格和慢放的 184 帧。

## 第 30 版独立复查

[逐帧记录和对照图片](../../Build/Evidence/Air30BlindReview/BlindReview-30.md)列出了 21 项观察。复查覆盖 11 段录像，在长片中看了 16,149 个原始帧。下表对应[问题清单](Issues.csv)中的编号。

| 录像 | 需要继续处理的现象 | 编号 |
| --- | --- | --- |
| 长片 J1–J3 | 人物和机体的影子不完整，蒙皮侧面拉伸，舱门附近的足部接触记录异常。 | SHD-01、MAT-02、ANIM-17 |
| 长片 J4–J6 | 11 次帧间隔超过 50 ms。入座时棚顶阴影突变，下降时行星表面斑纹突然消失。 | PERF-12、SKY-11、SHD-02 |
| 登机 B1–B4 | 过门槛时切换姿势，退出时镜头后跳，脚尖在支撑期移动，停步后右脚保持抬起。 | ANIM-13、CAM-25、ANIM-16、ANIM-14 |
| 登机 B5–B7 | 低头时露出领口断面，手指与把手错位，上层踏步有起伏。 | CAM-26、ANIM-15、ANIM-18 |
| 手动驾驶 M1 | 高度等快速变化的数字残留上一帧的笔画。 | INST-03 |
| 起飞与接近 F1–F5 | 巡航开始时机尾镜头突然后移，行星纹理重复，机翼过曝，星点闪烁，接近时有长帧。 | CAM-27、SKY-08、SKY-09、SKY-10、PERF-13 |
| 护航 S1–S2 | 开场镜头靠得过近，5.10 秒处同一画面连续显示十帧。 | PERF-12、CAM-28 |

[扶手前后对照](../../Build/Evidence/Air30Journey/Review/rail-match.jpg)中，两次路线位置相差不到 7 厘米，第 30 版画面中已看不到穿过人物的橙色切面。长片过门槛时镜头单帧位移降至 0.66 厘米，四段短片仍能看到身体切换姿势。部分鞋底被遮挡，需要从较低的侧面再拍一次。

自动检查先注入 20 个已知故障，全部触发对应提示。未改动的相邻帧通过对照。长片按四分之一秒取样 2,630 张，事件前后另列 9,876 帧。短片取样 155 张，事件前后另列 1,823 帧。相邻窗口合并计数。上面的独立复查另行统计。

[连续航程检查](../../Build/Evidence/Air30Journey/Review/review.json) · [护航短片检查](../../Build/Evidence/Air30Sortie/Review/review.json) · [故障植入与对照](../../Build/Evidence/Air30Journey/Review/seeded-checks.json)

全资产的 24 个方向、三种高度与距离，所有路线的正反向、步速和光照组合，动作中重载和暂停，以及连续两轮无新增问题的全面复查均未完成。
