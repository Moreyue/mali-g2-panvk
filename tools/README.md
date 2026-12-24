# Mali-G2 PanVK 本地移植工作区

这是单仓库 `mali-g2-project` 中的诊断与测试子目录。Mesa/PanVK 源码位于相邻的 `../driver/`；本目录保存诊断工具、可复现测试、捕获结果和发布物。

用户限定只修驱动，主线是游戏性能追平原厂（TOTK 为主，兼顾 LOR）。接手先读 [开发交接](docs/HANDOFF.md)。

## 导航

- [开发交接](docs/HANDOFF.md)：当前状态、约束、下一步、不要重复的实验，以及文档放置规则。
- 实验记录：[2.1–2.51](docs/EXPERIMENTS-2.01-2.51.md)、[2.52–2.68](docs/EXPERIMENTS-2.52-2.68.md)、[2.69 起](docs/EXPERIMENTS-2.69.md)。
- [开关](docs/KNOBS.md)：全部驱动和编译器开关的默认值、含义和测量结果。
- [构建与测试](docs/BUILD_AND_TEST.md)：WSL 出包、经 Resilio Sync 送到平板、链脚本、回归、离线分析、测量注意事项。
- [归档](docs/archive/)：旧交接快照、PRoot 时期的构建文档和 test10 时期的历史记录，不是当前操作清单。
- [设备端脚本](device/README.md)：用 adb 在平板上执行的采样、A/B 和测试链脚本。
- `fakekbase/`：假的 Mali 内核接口，在电脑上检查 Linux 版驱动。
- `analysis/`：计数器和指令构成的离线分析脚本。
- [目录与数据](docs/DATA_LAYOUT.md)：目录职责、哪些文件可重建、哪些证据必须保留。
- `artifacts/`：各测试版本的解包驱动和元数据。
- `fixtures/`：版本化测试输入与结果。

## 单仓库关系

| 相对路径 | 用途 |
| --- | --- |
| `../driver/` | Mesa/PanVK 驱动源码 |
| `./` | 工具、测试、证据和文档 |
| `../references/eden/` | Eden 相关只读源码摘录 |
| `../toolchain/` | 旧 PRoot 构建工具（已删除） |

实验构建在本地 `work/builds/`，早期发布包和未剥离符号在本地 `artifacts/`（test45–74），都不在 Git 里。

Policy marker: biblioklept
