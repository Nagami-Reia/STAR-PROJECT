# Universal Planetary Physics Solver

独立 SI 物理库，阶段版本 0.2.0。Node.js 22+，无需 npm 安装或网络依赖。0.2.0 的新增范围严格限于行星自转及其直接环境效应；0.1.0 的轨道和 N-body 实现及测试保留，但未扩展。

## 运行

```text
node --test
node validation/run.mjs
node validation/rotation-environment.mjs
node demo/four-planets.mjs --write
node benchmarks/rotation.mjs
```

## 消费端

使用 `node cli.mjs test/fixtures/rotation-environment-request.json` 生成 v0.2 单时刻环境 JSON；四行星演示命令另生成可选择多个时刻的样本包。在轨道星图的「数据」页导入，右侧行星档案显示该采样点的太阳时、昼夜、入射辐照和来源。导入样本使用自己的历元；星图轨道时钟和项目设定保持独立。

多速率模块在同一时刻按依赖顺序执行，优先级仅在可执行模块间决胜。首个提供方样本晚于消费者时，调用方需提供初值或调整采样间隔。一次 `advance` 成功后同时提交状态、时钟、排程和诊断。模块更新应同步，状态写入通过 `StateStore`。模块私有状态若需参与回滚，应提供成对的 `serialize` 和 `restore`，文件写入或发送消息等外部操作应在提交后由消费者触发。

## 0.2.0 实现

| 部分 | 当前能力 |
|---|---|
| 仿真核心 | 权威状态、统一时钟、模块注册与所有权检查、确定性多速率调度、诊断、v0.2 快照恢复 |
| 刚体自转 | 任意轴、顺/逆行、任意正负时刻、解析相位、`[w,x,y,z]` 四元数、旋转矩阵 |
| 坐标 | 系统惯性、行星体固、局部 ENU；位置、方向和含 `ω×r` 项的速度；显式可配置 UE 轴适配器 |
| 恒星边界 | 可替换的恒星方向和法向辐照度；球形表面、平行光线，不依赖轨道计算 |
| 局部环境 | 天顶角、高度角、方位角、地方太阳时、晨昏、次恒星点、日平均/日积分辐照 |
| 旋转动力学 | 表面速度、科里奥利、离心和有效重力辅助函数，不冒充天气或环流模型 |
| 热力耦合 | 局部吸收短波接入现有两层灰体柱；四行星演示以多速率模块运行 |
| 数据协议 | `result-v0.2.schema.json`、明确 SI/参考系/四元数顺序、来源与实验参数标记 |

## 数据边界

仓库已确认四行星自转周期为 Meridian 29 h、Ferrum 19 h、Rime 44 h、Cinder 33 h。轴倾角、初始姿态、初始相位、恒星法向辐照度、Bond 反照率与热物性没有被擅自设为正式值。`demo/four-planets.json` 将这些字段明确列为实验边界或暂定参数。

Unreal 适配必须显式提供轴映射、目标手性和 100 cm/m 的比例。库不会在缺少项目约定时猜测 UE 四元数顺序或世界轴。HTML/Atlas 可直接消费 v0.2 JSON；求解器不改变 Atlas UI。

## 验证与限制

单元测试覆盖原 0.1.0 回归以及自转周期、负时间、逆行、任意轴、长时相位、参考系往返、有限差分速度、昼夜几何、球体截获功率、旋转力、调度、快照和所有权冲突。`validation/rotation-environment.mjs` 独立检查一周转闭合、坐标往返和 `πR²S`。当前没有三维大气环流、云微物理、季节、公转或力矩驱动自转。

[数学与约定](research/RotationMathematics.md) · [科研架构与许可证](research/ArchitectureReferences.md) · [游戏兼容矩阵](GAME_COMPATIBILITY.md) · [进度与限制](PROGRESS.md)
