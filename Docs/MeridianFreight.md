# Meridian 地表采矿与货运

按 **N** 打开导航簿，右栏显示区域货运目录。选择 **RF-01 · Aster Freight Exchange** 可设置货运站航点并展开该区矿站。每行显示站型、从当前位置量得的球面距离和初始方位。搜索框接受名称或编号。在主泊位侧边的调度台按 **F** 可打开该区清单。在默认布局中，从 RF-01 飞往 **R01-D1-S001 · Aster Claim 01** 的地表航程约 447 公里，飞往 **R01-D1-M001 · Aster Works 01** 约 537 公里。

驾驶舱显示当前航点。长途飞行可以使用现有量子驱动，升至基准面以上 10 公里，长按 **B**，对准航标并完成 6 秒校准，再按住鼠标左键发航。驱动在目标约 15 公里外交还控制。从双列进近灯进入泊位，按 **左 Alt** 进行精细移动。降下并确认驾驶舱显示 **LANDED** 后，按 **F** 起身，在侧门开门并沿舷梯下船。在矿站终端按 **F** 查看矿种和所属货运站，选择 **Return to** 设置返航目标。**F5** 可保存当前航点、飞船与人物位置。

## 步行进入地面建筑

在 **R01-D1-S001** 的主泊位沿黑色格栅走向带橙色折角信标的作业舱。上坡道后靠近双开门，按 **F** 呼叫外门，等绿字 **OPEN** 再向前。走到两门之间，离开门槛后按 **F** 加压。气闸达到 75 kPa 后内门打开。工作台上方显示站号和房间用途，侧窗可以看到实际场地。

返回时，在室内靠近内门按 **F**。进气闸后按 **G**，等气压降到当地室外值，外门打开后就能走出。两扇门互锁，门槛被占用时暂停关门。HUD 中的 **LOCK** 表示气闸压力。**F5** 和 **F9** 仍使用原有存档。恢复门槛上的存档时，只打开玩家所在的一侧。

小站有作业舱与设备舱。中站另有第二对舱体和放大的维修舱。区域货运站的 30 座转运仓、门楼两翼和物流中心均开放入口层的值班室，另有一座独立员工舱。工业库容、筒仓和吊机没有开放为人员空间。Quarry 04 和 Geological Exchange 的任务柜台保留，旁边分别增加岩芯室与档案室。

## 目录与场地

默认种子为 84127。半径 1,500 公里的主场景由连续岩质地表组成。系统将 162 个 Fibonacci 等面积球面候选点分配给六个服务区，每区保有 20 座小站、6 座中站和 1 座货运站。矿区按货运站周围方位分组，每座矿站先在所属单元内寻找已记录的岩床。重选使用固定种子与局部球冠面积采样。候选足迹检查大圆间距、32 公里都市保护圈、任务标志、岩体、坡度和各泊位进场净空。

| 站型 | 规划足迹 | 可识别设施 |
| --- | --- | --- |
| 小型矿站 | 130 × 80 米 | 采集面、钻塔或集料设备、输送带、储料箱、带能源板的机组、一处泊位和化验终端 |
| 中型矿站 | 204 × 150 米 | 分拣输送、立式料仓、维修棚、独立装卸面与门架 |
| 区域货运站 | 3,000 × 2,700 米，8.10 平方公里 | 六个泊位、仓库装卸门、堆场、起重门架、场内道路、进近灯与调度台 |

站点坐标系以当地径向为上方。道路和地基按场地局部坡度铺设，各泊位独立校平。货运站按片区启停查询碰撞。飞船与人物分开后，两处周围都保留所需设施。读档前先准备两处支撑面。

查到岩体时，目录保留源岩床名称。可识别的盆缘碎板使用抛射物分类。缺少近场岩体时，清单写明低坡地表或坡地采样依据。地点、开采设施与商品分类都可以从站点清单核对。既有 Quarry 04 和 Geological Exchange 保持原任务入口。新站复用地表坐标航点和双代存档，按站号复选同一项。

## 区域物流中心主楼

每座区域货运站在主泊位以南布置一座带有斜脊标识墙的物流主楼。五条栈桥连通双翼装卸台、中央转运线和两侧工艺设施。主楼复用站点的径向坐标系，中心位置为站点局部坐标（62，−396）米，位于原有 3,000 × 2,700 米地块内。

模型与贴图源文件位于 [ArtSource/LogisticsCenter](../ArtSource/LogisticsCenter)。依次运行 [PBR 图集生成器](../Tools/LogisticsCenterFinishes.py)、[Blender 模型脚本](../Tools/ModelLogisticsCenter.py) 和 [UE 导入脚本](../Tools/ImportLogisticsCenter.py) 可重建资产。Blender 脚本接受 `-- <输出.blend>` 参数，保存打包纹理的可编辑副本。UV0 索引材质图集，UV1 以 3.2 米为周期铺设接缝、螺钉和表面细纹。

在 Windows Development 包中运行 `StarProject.Freight.Catalog+StarProject.Freight.CenterSurvey`，通过 `-FreightEvidence="<目录>"` 指定截图和日志目录。验收逐站检查实例和卸载重返，读取四级烘焙 LOD 的材质区段与 UV，输出 GPU 深度轮廓、双向实景、透视摇镜序列及三处 LOD 边界的往返进近图。

使用带 NumPy 和 OpenCV 的 Python 运行 `Tools/MeasureLogisticsCenter.py <五张原图目录> <实景目录>`。总平面按图 1 的连续主体逐像素计算交并比。斜脊按图 4 的可见外轮廓与附属高桅计算交并比，仅对齐宽度与基线。两项各须达到 80%。图 3、4、5 的四个墙角用于透视校正，另用金色徽记检查独立地标位置。材质稳定性检查使用真实透视镜头，在建筑像素内比较固定、正反摇镜及远距往返的亮度变化。

## 构建与复验

配置入口为 [DefaultGame.ini](../Config/DefaultGame.ini) 的 `[MeridianFreight]` 段。`Hubs`、`Small`、`Medium` 控制数量，`Seed` 控制候选序列，`SeparationKm` 指定站点间隔下限，`RegionSpacingKm` 指定货运站间隔下限。过大的间隔可能耗尽可用候选，游戏日志会记录实际数量。

小矿站和中矿站的作业舱以赭橙色分节肩板、深色门框、带锁扣的检修盖和独立千斤顶构成。入口坡道连接黑钢格栅栈道，中矿站的回形栈道串联作业舱、成行歧管及深灰机务平台。货运站主泊位后方设有双塔处理楼。道路双边线通向标有 REFINERY 和 SECURITY 的两个通道，右侧值守室、烟囱外护栏、背面检修塔及灯具均为立体构件。六组外围转运仓配有卷帘装卸口和门架。

单独重建模型时，可将 `MERIDIAN_FREIGHT_MESHES` 设为以逗号分隔的网格名，供建筑建模与资产导入脚本使用。空值会重建全部网格。

在含 NumPy 和 Pillow 的 Python 环境执行 [图集烘焙脚本](../Tools/FreightFinishAtlas.py)，用 Blender 后台运行 [设备与建筑建模脚本](../Tools/ModelFreightEquipment.py)，再用完整 UE Editor 运行 [资产导入脚本](../Tools/ImportFreightEquipment.py)。建模脚本调用 [建筑外壳](../Tools/ModelFreightArchitecture.py) 与 [室内构件](../Tools/ModelFreightRooms.py)。图集存放颜色、法线、环境光遮蔽、粗糙度、金属度与自发光。第二套 UV 以 2.8 米为周期叠加细纹。Blender 在构件接缝处烘焙顶点遮蔽。UE 导入时另建[地面磨痕投射材质](../Tools/ImportFreightContact.py)，贴合支脚及堆场下的实际地面。

用 Blender 后台运行 [资产库脚本](../Tools/FreightBlenderLibrary.py)，在 `--` 后传入输出的 `.blend` 路径，可将 22 个模型和四张共用贴图打包为可编辑文件。文件内组装了五个带窗户和门扇的入口。物流中心主楼使用上节的独立资产管线。

在打包版运行 `StarProject.Freight.RoomAudit+StarProject.Freight.RoomCheckpoint+StarProject.Freight.RoomViews+StarProject.Freight.RoomWalk`，传入独立的 `-SurveyTestProfile=RoomCheck` 和 `-FreightEvidence="<目录>"`。逐栋检查写入 `rooms.csv`。实景镜头和步行抽验按站号定位到现场，步行测试从门外用正常按键进出，另加 `-RoomFilm` 可记录第一座作业舱的往返画面。

从仓库根目录运行以下 PowerShell 命令。验收驱动使用独立测试存档。显存采样通过 DirectX 的本地显存段获取游戏进程用量。安装 nvidia-smi 的机器还会记录整卡用量。

```powershell
$delivery = Join-Path $PWD 'Build/MeridianLandRoutes/Release'
.\PackageWindows.ps1 -EngineRoot 'E:\UNREAL ENGINE\UE_5.8' -ArchiveDirectory $delivery
.\Tools\VerifyFreight.ps1 -Delivery $delivery
.\Tools\TestCheckpointRestart.ps1 -Game "$delivery/Windows/StarProject.exe"
python Tools/FreightAtlas.py "$delivery/Evidence"
python Tools/AuditFreightRoutes.py "$delivery/Evidence"
python Tools/FreightFootage.py "$delivery/Evidence"
python Tools/FreightPerformance.py "$delivery/Evidence"
```

[打包版验收报告](../Build/MeridianLandRoutes/Release/验收报告.md)包含三种站型的实机视图、跨区航线逐条记录与性能结果。
