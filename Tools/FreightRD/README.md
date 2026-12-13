# Freight RD · 货运研发工作台

基线为 STAR-PROJECT main `c69d52776a1803dbbd61401d47338ff3dc895dd3`，包含已合并的 PR #19。四个交接模块共用一套 `star.rd/1` 数据契约及本地服务，另有集成回放。保留 [原始比较报告](docs/Handoff_Evaluation.md) 和 [交换契约](CONTRACT.md)。

本工具使用合成情景和只读导出的数据。设施预约是模拟凭据，预测金额以整数分为底层单位，界面显示 CR。不会改变正式报价、库存、账本、SaveGame 或 Unreal 运行逻辑。

## 运行

从仓库根目录执行，Node.js 22+，无需 npm 安装。路线、集成回放与全套验证需要支持 GNU 风格参数的 C++17 编译器，默认尝试 g++ 或 c++，也可用 CXX 指定。服务只监听 127.0.0.1，打开终端打印的地址。

~~~sh
node Tools/FreightRD/start.mjs demo
node Tools/FreightRD/start.mjs route
node Tools/FreightRD/start.mjs facility
node Tools/FreightRD/start.mjs economy
node Tools/FreightRD/start.mjs design
node Tools/FreightRD/verify.mjs
~~~

可在模块名后指定端口。默认是 demo，端口由系统分配。验证从任何工作目录启动，默认不覆盖已存的示例和基准。手动再生成对照数据时，从本工具目录运行对应的 `tests/route.mjs --write` 或 `tests/demo.mjs --write`。浏览器测试脚本使用 Python Playwright，支持 STAR_RD_MODULE 环境变量选择页面。JSON Schema 检查可从本目录运行 `python tests/validate.py`，需要 jsonschema。

## 结构与兼容性

- `base/` 存放共有校验、输入输出 schema、Aster 基线示例和 ExportNetwork v1 导入器。用 `node Tools/FreightRD/base/import.mjs network.json` 输出研究情景。
- `route/` 在既有 ActiveJobPlanning.h 之上增加有界滚动、局部搜索、ALNS 等对照，所有可行性判断仍由同一个原生头文件完成。
- `facility/` 模拟服务可用性、预约和取消，输出收发货凭据，不创建真实交接。
- `economy/` 委托既有 EconomyLab / MarketRuntimeLab 计算，通过研究情景做策略和压力对照，复用主仓库配置及经济 C++ 头文件。
- `design/` 为同一组交互视图和 EN/ZH 设计样例，字体沿用 FreightMarketUI 下的 OFL 文件。
- `demo/` 把需求、路线、预约和预计结算串联。随包合成样本为 4 单、8 站、1,620 秒和 844.85 CR。尚未覆盖已上船/归还的集成回放和真实 UE 场景。

从交接 ZIP 采用 Integrated Demo 的单一文件树，避免重复导入四套相同依赖。不会替换 PR #19 的市场、接单和 Active Jobs。
