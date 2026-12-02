# 子午港主城表面

核心路线从子午快线经主城总站、枢纽、玻璃天桥到商贸圆顶的 Geological Exchange。项目以厘米建模，城市布局使用米。远处塔楼的白色包板、深蓝窗带和带冠塔顶与可步行的拱廊使用同一批表面。路标、灯条与交易屏有独立的发光面。

## 从工程重新生成

在仓库根目录使用带 NumPy、Pillow 的 Python，UE 版本为 5.8.4。

```powershell
python Tools/StationSurfaces/FinishTiles.py
python Tools/StationSurfaces/Author.py --engine 'E:/UNREAL ENGINE/UE_5.8' --work Build/CivicMaterialStudio
.\PackageWindows.ps1 -EngineRoot 'E:/UNREAL ENGINE/UE_5.8' -ArchiveDirectory 'E:/STAR PROJECT/Build/CivicPlayable'
```

五张 512 × 512 的线性贴图包含明度、法线 XY 和粗糙度。种子固定，骨料跨纹理边界绘制，法线使用首尾相接的差分。UE 以线性 Masks 模式导入，运行时使用 mipmap 和显式屏幕导数。16 个材质均有实际 UE 资产，可在材质编辑器中打开。若也需要从头生成历史站台或塔楼材料，请在这些生成步骤之后执行本页的表面生成。

生成工具在工作目录中建立一个只装载材质的临时 UE 工程，以相同的虚拟路径更新材质。这样可以编辑运行时由类构造函数持有的资产。脚本核对材质图、生成器和着色器版本以及线性贴图的内容指纹，成功后将变化的资产复制回游戏。使用 `--project <工程根目录>` 可以在工程副本上工作。使用 `--sample` 可仅生成样段涉及的表面。

## 比例与构件

| 位置 | 场景尺寸和处理 |
| --- | --- |
| 总站出口 | 两道既有门框的柱中心相距 890 cm，每柱宽 58 cm，净开口约 832 cm。正面钢板宽 30 cm，钢板两边各有 2.4 cm 的密封收口和 3.5 mm 倒角。 |
| 枢纽呼梯处 | 开口约 332 × 279 cm。三边有包板，内侧可见细密封条和 4 mm 倒角的钢压条。呼梯柱在实际交互位置。 |
| 铺地 | 64 cm 水磨石纹理覆盖，约 2–8 mm 的碎粒；站台分仓 180 × 240 cm，天桥 120 × 240 cm，分隔条约 3.2 mm。96 cm 的矿物地坪纹理用于室外铺面和石材。 |
| 外墙屋面 | 陶瓷板 120 × 240 cm，锌板 60 × 240 cm，石材基座 160 × 80 cm。三种板件共用 32 cm 的折边条带，色差与沿缝积尘随板件变化。远处窗带单独控制窗格、反射与少量室内亮窗。 |
| 天桥 | 原结构横梁宽约 12 cm。内侧新增截面 4.8 × 4.8 cm 的抓握扶手，安装高度 101 cm，以 1.9 cm 的斜切圆角形成高光。沿拱脚设连续密封条，透明板、压条、灯带分别控制。 |
| 交易台 | 工作台宽 370 cm，高约 105 cm。前沿收边有 4 mm 倒角，读卡器有独立金属背板和发光显示面。侧窗使用透明玻璃。 |

材质里的使用痕迹在城市坐标中定位。总站入口、呼梯转角与柜前以粗糙度体现人流磨光，天桥抓握高度有局部抛光。柜台前沿两处小磕痕有独立位置。沿刷纹方向采样钢材和铜材，在网格实例上按最长加工轴定向，在等比加工件上使用顶点切线。玻璃将清洁带、底边积尘与斜视反射分开。向阴面和楼板底面加入低强度的冷色漫反射补偿，站台与柜台另有带距离裁剪的矩形灯。

骨料、分隔条、磨砂钢、高透玻璃与锌板均参考实际材料。可见尺度和游戏内着色参数按场景曝光调校。[NTMA 水磨石](https://ntma.com/tech-specs/types-systems/epoxy-terrazzo/) · [Outokumpu 表面加工](https://www.outokumpu.com/en/products/product-ranges/deco) · [Pilkington 高透玻璃](https://www.pilkington.com/en/gbl/architectural-and-technical-glass/product-categories/enhanced-visibility/pilkington-optiwhite) · [VMZINC 屋面板](https://www.vmzinc.com/en-gb/technical-support/general-technical-recommendations/roof-and-wall-build-ups)

## 打包版复查

```powershell
python Tools/StationSurfaces/SurveyRun.py Build/CivicPlayable/Windows/StarProject.exe Build/CivicReview views1080 views1440 finalwalk movie perf1080 perf1440 checks
```

固定机位输出无界面的原始 PNG、视角坐标和画质设置。连续路线通过玩家的移动、转向、乘车、呼梯和交互输入录制，JPEG 旁的时间表用于恢复实时时长。性能模式单独运行同一路线，关闭截图读回。每帧输出 RHI GPU 耗时和游戏帧间隔，每 0.2 秒查询一次当前进程在显卡本地内存中的驻留量。步行检查额外记录两侧机位、实际移动距离和打包运行时的材质绑定。
