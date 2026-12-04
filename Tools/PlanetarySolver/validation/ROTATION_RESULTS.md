# Rotation-environment validation results

Run on 2026-12-04 with Node v24.22.3, Darwin 24.6.0 arm64.

| Check | Result | Acceptance |
|---|---:|---:|
| Existing 0.1.0 regressions | 10/10 pass | no failure |
| New rotation/environment tests | 8/8 pass | no failure |
| One-period quaternion closure | 0 | < 1e-12 norm |
| Body/inertial round trip | 1.2561e-15 m | < 1e-12 m |
| Numerical sphere intercepted power | 1.4721e-8 relative error | < 2e-5 |
| Four-planet publications | 24 per planet per rotation | exactly 24 |
| Demo scheduler updates | 1,506–3,456 per planet | deterministic count |
| Repeated demo output | byte-identical; SHA-256 `76e61c41ca10b5e667a765aeae932e215b180ab59785c3aaf13fbc0cf6724be8` | exact match |

The legacy validation also reproduced the standard-atmosphere pressure errors (−0.0599 Pa at 11 km and −0.0126 Pa at 20 km), fourth-order thermal timestep convergence and conservative zonal energy ledger. Wall-clock timings are kept out of the generated physical result so repeated demo runs are byte-identical.

The four-planet temperatures are not validation against game canon. They use the explicitly experimental 900 W/m² stellar boundary, albedo 0.3 and provisional two-layer heat capacities in `demo/four-planets.json`.

## Reproduction

```text
node --test
node validation/run.mjs
node validation/rotation-environment.mjs
node demo/four-planets.mjs --write
```
# 调度与星图消费复验

- `node --test` 在 Node 24.22.3 通过 27 项。故意让后续时刻的模块抛错，确认之前暂存的写入、模块私有状态和排程都回滚。0.1 s 步长推进 1,000 s 执行了 10,000 次，分段推进和快照恢复得到相同终态。
- `node validation/rotation-environment.mjs` 得到周转闭合误差 0、参考系往返误差 1.2561e-15 m、截获功率相对误差 1.4721e-8。`node demo/four-planets.mjs --write` 生成每颗行星 24 个样本，复跑 SHA-256 为 `0a745451f387ec3f57e620521264f367622ba20ceb82d8935d74e403260d6843`，结果逐字节一致。
- `node Preview/tests/planetary-environment.cjs` 在 Edge 无头模式实际加载离线星图。真实 CLI 文件显示 Meridian 12:00 和 900 W/m²。无效版本被拒绝，之前的合法样本仍在。四行星文件切到 Ferrum 第 12 个样本后显示 34,200 s、00:00、夜、0 W/m²。

