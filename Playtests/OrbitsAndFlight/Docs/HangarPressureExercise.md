# 机库压力脉冲试验

在便于观察的机库空地进入 Standalone，面朝空地，打开控制台执行 `StarProject.HangarPulse Air`。练习会在视线前方放置近处的轻箱和重箱、一个远处货箱以及一个有遮挡的货箱。青色线框显示当前波前，日志记录到达时刻和传给货箱的冲量。执行 `StarProject.HangarPulse Vacuum` 可对照没有气体传播的场景。再次执行任一命令会清理上次练习。

Common App 的 Node 求解器在固定步长上提交抵达事件，按目标 ID 去重，检查点恢复后保留事件记录。Unreal 使用通过数值交叉验证的便携 C++ 核心，由游戏帧采样货箱运动并解析波前交点，然后向 Chaos 提交点冲量。练习速度和冲量是便于观察的游戏参数。遮挡采用直达路径检测，舱内反射、舱体泄压、驾驶员和飞船受力尚未接入。

## 复验

从仓库根执行以下命令。C++ 检查可使用其他支持 C++17 的编译器。

```powershell
Push-Location Tools/PlanetarySolver
node --test
Pop-Location
zig c++ -std=c++17 -Wall -Wextra -Werror -pedantic Tools/PlanetarySolver/validation/pressure-pulse-native.cpp -o pressure-pulse-native.exe
node Tools/PlanetarySolver/validation/pressure-pulse-parity.mjs pressure-pulse-native.exe
```

Node 共 31 项通过，覆盖同冲量下的质量差、偏心冲量、移动物体穿越、遮挡、真空、30/120 FPS 调用与快照恢复。独立 C++ 断言通过。UE 5.8 的 Win64 构建在 SDK 检查时中止，当前环境缺少 Windows SDK `10.0.19041.0`。编辑器内的货箱运动还需实机验证。
