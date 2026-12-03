# 远星星图与求解器接口

星图以只读方式接收星历，通过 window.systemAtlas.setEphemeris(provider) 注入。省略参数可恢复星图随附的演示实现。

| 方法 | 返回值 |
|---|---|
| state(dataset, bodyId, elapsedSeconds) | { p, v, period? } 或 null |
| trajectory(dataset, bodyId) | 系统坐标点数组，或 null |

p 是三个分量的系统惯性位置，单位米。v 的单位为米每秒。period 和 elapsedSeconds 的单位为秒。elapsedSeconds 相对于所选数据集的历元。trajectory 与 state 共享系统坐标轴和原点。返回 null 表示缺少数据。查询为同步只读，供视口和距离工具调用。相同轨道的采样可以由提供方缓存。

dataset 当前取 canon 或 demo。星体编号沿用 Meridian 1、Ferrum 2、Rime 3、Cinder 4、Star 5。项目设定缺少星历时绘制不带物理单位的示意图。默认提供方复用现有演示传播，不增加新的物理模型。

实验半长轴按 Ferrum、Cinder、Meridian、Rime 排列，分别为 0.70、1.05、1.58、2.30 AU。星系视口对距离线性投影，行星图标独立放大。小行星带在 1.88–2.10 AU，粒子位置固定。近轨对象的高度和姿态属于只读示例，使用独立显示尺度，近轨图尚无时间推进。待项目赋予近轨对象稳定 ID 后，可沿用星历查询扩展这部分。

建议求解器独立 PR 先确认正式历元、系统坐标约定、轨道来源和上游气候求解器的时间契约。正式半长轴、天体热力数据与实验布局分别管理。
