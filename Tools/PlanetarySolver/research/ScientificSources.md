# 科研算法与独立验证基准

本记录区分源码核对、可复跑实验设计与已经运行的结果。下列 GMAT、SPICE、POISE 和 ROCKE-3D 实验是外部验证用例。这里只核对了公开源码或文献，运行结果见验证目录的独立记录。

## GMAT · 轨道误差的独立数值基准

NASA GMAT 将传播命令、动力模型与积分器分开。传播命令管理传播器状态、纪元及终止条件。RungeKutta89 初始化采用 Verner 的嵌入式 8(9) 阶系数，可用自适应积分对照项目中的解析 Kepler 传播和固定步长 Verlet。两种数值方法的用途不同。高阶轨迹结果适合短期对照，长期能量行为还需观察固定步长辛方法的误差包络。GMAT 仓库使用 Apache-2.0。此处复用方法和配置思路。 [Propagate.cpp](https://github.com/nasa/GMAT/blob/main/src/base/command/Propagate.cpp) · [RungeKutta89.cpp](https://github.com/nasa/GMAT/blob/main/src/base/propagator/RungeKutta89.cpp) · [Verner 1978](https://doi.org/10.1137/0715051) · [GMAT license](https://github.com/nasa/GMAT/blob/main/LICENSE) · [Hairer、Lubich、Wanner 2003](https://doi.org/10.1017/S0962492902000144)

| 用例 | 固定配置 | 优先验收量 |
| --- | --- | --- |
| 单中心蒙特卡洛 | 同一中心体 GM、惯性轴、纪元和笛卡尔初值。引力只保留中心点质量。覆盖 e=0、0.4、0.9，以及接近抛物线的束缚轨道 | 同一 TDB 采样时刻的位置/速度范数误差。区分元素恢复误差和传播误差，比较步长和容差收敛 |
| 三体太阳系子集 | 共同太阳系质心惯性系，统一 GM，初值取同一版本 JPL 星历。力模型固定后扫 Verlet 的 h、h/2、h/4 | 有限时间位置误差的二阶收敛、能量误差包络、总线动量及角动量漂移 |
| 真实星历 | 对照 JPL 几何状态。冻结时间尺度、中心体、框架、GM 数据版本和输入历元 | 单独列出测得残差。两体和完整太阳系星历之间的残差含真实摄动，不能用作纯积分误差 |

若只跑单中心验收，GMAT 的中心体、重力场次数阶数、三体扰动、阻力、太阳辐射压和相对论选项都要固定并记录。在软件间比较之前先做 t=0 往返，优先报告位置米、速度米每秒的绝对误差，同时报告对应特征尺度。Verlet 的时间可逆性也可以独立做前进再后退实验；多体近距离会合会缩短局部动力学时间，固定步长结果需要重新检查。

## NAIF SPICE · 参考系与状态导数

CSPICE 的位置旋转用 pxform，六维状态旋转用 sxform。对共享原点，状态变换矩阵的四个块是 R、0、dR/dt、R。若还改变原点，要另加原点位置和速度。验证刚体角速度项时，选固定在地表的点，让本地速度为零，并确认惯性速度与地球自转吻合。再用非零本地速度验证叠加项。sxform 的 et 是自 J2000 起的 TDB 秒。spkezr 用 NONE 取得几何状态，避免光时和恒星像差混入动力学。SPICE 的公开下载与使用受 NAIF 自有许可约束。 [sxform](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/C/cspice/sxform_c.html) · [pxform](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/C/cspice/pxform_c.html) · [spkezr](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/C/cspice/spkezr_c.html) · [NAIF 使用规则](https://naif.jpl.nasa.gov/naif/rules.html)

推荐保存可审计的最小夹具。加载指定 PCK 与闰秒核，将解析同名坐标系的轴向与角速度作为输入，保存原始 6×6 变换矩阵、TDB 秒、内核版本及校验和。分别报告位置误差、速度误差以及转回原参考系后的残差。若使用高精度 ITRF93，需要相应地球旋转二进制 PCK；项目的常角速度旋转模型与真实章动、极移和 UT1 变化之间存在物理模型差异。 [NAIF 通用内核目录](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/) · [NAIF 参考系手册](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/C/req/frames.html)

## 灰体辐射、基础大气与热力账本

纯吸收 LTE 薄层的单射线形式解为 I_out = I_in e^(−τ/μ) + B[1−e^(−τ/μ)]。其中 τ 是法向光学厚度，μ 是射线与法向夹角的余弦。恒定源函数允许用真空、饱和和分层组合三个极限验收。把半球平均的有效发射率与单射线透过率分别定义。灰体或单带有效吸收只提供低阶能量约束；光谱、散射、非灰强吸收和压力展宽另有模型。 [Guillot 2010，辐射平衡](https://doi.org/10.1051/0004-6361/200913396)

NASA/TM—2005-213659 的附录 A 提供与当前分层静力模型匹配的独立表值。采用位势高度时，11 km 的温度为 216.65 K、压力为 22,632.06 Pa，20 km 为 216.65 K、5,474.89 Pa。测试需从低层依次传播，且要在层界同时检查温度、压力连续性。几何高度必须先换算成位势高度。1976 标准大气包含更高层的组成变化，当前均匀理想气体模型的对照范围限于适用的低层。 [NASA 标准大气 1976](https://ntrs.nasa.gov/citations/19770009539) · [NASA/TM—2005-213659 表 A1](https://ntrs.nasa.gov/api/citations/20050207438/downloads/20050207438.pdf#page=39)

两层热力系统应独立累计 E = C_sT_s + C_aT_a 与顶层通量积分。每个内部传热项必须在两层中使用大小相同、符号相反的离散增量。固定强迫且无大气短波吸收和显热交换时，T_a = 2^(−1/4) T_s，净吸收 F = (1−ε/2)σT_s⁴。它同时检验发射率、各层热通量和长期收敛。ε = 0 的大气温度是无约束的，只有表面平衡可验收。热力积分还要用 h、h/2、h/4 检查截断误差。能量闭合和数值精度分别验收；闭合通过时，温度演化仍可能因为步长过大而偏离真解。 [North、Cahalan、Coakley 1981](https://doi.org/10.1029/RG019i001p00091)

## VPLanet POISE · 纬度气候与异步时间尺度

POISE 源码逐日用恒星通量、日心距离、太阳赤纬及日落时角计算各纬带入射，显式处理极昼极夜。季节性气候更新包含松弛迭代，冰盖输运使用 Crank–Nicolson 与三对角求解。论文中的陆地和海洋占同一纬度格点的不同面积份额，具独立热容与反照率；地表与空气双层的状态定义有区别。冰流、季节能量平衡和轨道演化采用不同时间步和更新周期。VPLanet 仓库许可为 MIT。 [POISE 源码](https://raw.githubusercontent.com/VirtualPlanetaryLaboratory/vplanet/main/src/poise.c) · [Deitrick 等 2018，II.1 与冰盖更新](https://arxiv.org/html/1805.00283) · [VPLanet 许可](https://github.com/VirtualPlanetaryLaboratory/vplanet/blob/main/LICENSE)

建议先在 x=sin(纬度) 的等面积网格实现面通量差分。常数扩散系数 D 情况下，制造解 T = T₀ + A P₂(x) exp(−6Dt/C) 能同时检验极点零通量、纬度扩散符号与解析衰减率。全局求和后，内部相邻面通量严格两两抵消。再用偏心率 0、轴倾角 0 的日日照检查全表面平均为恒星常数的四分之一，随后引入极昼极夜和轨道速度随时间变化。冰反照率反馈单独作为非线性阶段验收。

## ROCKE-3D 2.0 · 高阶气候对照

NASA GISS 的 ROCKE-3D 2.0 在 ModelE 基础上切换 GISS 或 SOCRATES 辐射方案。论文与发布资料给出编译前 rundeck 配置、温室气体模块边界、NetCDF 诊断、光谱表和重启场。SOCRATES 的光谱表与大气成分、压力温度范围相匹配；不能只调统一灰体吸收系数来替代谱带变化。论文表中记录了对照实验的网格、辐射方案和海洋配置，比较时固定这些项。完整源发布与实验数据可下载。代码、光谱输入和输出数据的许可需要按各自发布来源核对。 [ROCKE-3D 2.0 论文和代码／数据说明](https://gmd.copernicus.org/articles/18/5825/2025/) · [GISS 源码快照](https://simplex.giss.nasa.gov/snapshots/) · [版本冻结记录](https://zenodo.org/records/14721185)

可选两组基准。第一组用规定海表温度的现代地球，以顶层短波反射、长波出射、净能量作为诊断，优先验证符号、单位和面积加权。第二组选固定海洋热传输的 aquaplanet，比较纬向温度和顶层净能流对 CO₂ 与辐射方案的敏感性。ROCKE-3D 论文记录了不同辐射方案下雪团不稳定性和不同海洋配置的较大偏差，因此单列灰体模型只能比较受控条件下的通量、趋势和模型适用范围。多维环流、云、海冰与海流需要高阶模型或独立参数化。
