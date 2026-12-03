# CSPICE 与 DE421 外部验证

在本机实际运行了 SpiceyPy 8.4.0 所携带的 NASA/JPL CSPICE N0067。轨迹数据由 SPK 核生成，地球参考系测试同时使用 PCK 姿态核。仓库只保存压缩后的数值样本和核文件 SHA-256。完整核文件从其原始来源取得。[SPK 目录](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/spk/planets/a_old_versions/) · [PCK 目录](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/pck/) · [DE440 GM](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/pck/gm_de440.tpc)

从求解器工程目录执行。普通验证只有 Node 依赖，重新生成夹具需要安装 SpiceyPy。生成时可选择与夹具哈希一致的公开核镜像。

```text
node validation/jpl-compare.mjs --write
node validation/jpl-gravity.mjs --write
python -m pip install spiceypy==8.4.0
python validation/jpl-generate.py PATH_TO/de421.bsp PATH_TO/pck00010.tpc
```

- 两体模式以四个星体系统质心的真实日心状态作初值，使用 ECLIPJ2000、TDB 和无光行差的几何状态。跨 30 天六个时刻，最大位置残差 490.69 km，最大速度残差 0.378 m/s。两体模式的验收用途是短期低精度演示和解析守恒验证。差值包含物理模型差异以及 DE421 星历与 DE440 GM 的代际差异。
- 多体模式使用太阳和九个相对太阳系质心的状态作初值。90 s 步长在相同时刻的最大位置残差 9.758 km，对本模型更小步长的检验不能用拟合星历残差的单调性替代。900 s 时外部残差更小，是步进误差与动力学差异抵消的迹象。以 90 s 运行作有限精度的内部参照，900 s 与 300 s 的最大位置差分别为 5.421 km 与 0.554 km。
- 状态变换将实际的 IAU_EARTH→J2000 六维变换与地球的日心平移合成。用 CSPICE 输出的 6×6 矩阵乘法验证位置和速度，而非仅验证三维正交旋转。三个时刻的最大逆变换位移差为 5.89 µm，速度差为约 3.42×10⁻¹⁰ m/s。正变换在所记录的浮点精度下相同。[SPKEZR](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/C/cspice/spkezr_c.html) · [SXFORM](https://naif.jpl.nasa.gov/pub/naif/toolkit_docs/C/cspice/sxform_c.html)

DE421 比较用于外部基准，不能用 30 天误差推断长时积分性能。当前牛顿积分没有相对论、行星非球形项和优化天体质量参数。IAU_EARTH 是通用姿态模型，此处未验证高精度地固测地坐标。
