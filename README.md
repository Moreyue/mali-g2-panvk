# Mali-G2 PanVK 单仓库工作区

本目录集中保存 Mali-G2-Ultra-NX（Valhall v15）Android PanVK 移植所需的源码、诊断工具、测试证据、发布物和外部参考。它是唯一的项目 Git 根目录，旧驱动与工具仓库的历史均已合并保留。

接手开发先读 [开发交接](tools/docs/HANDOFF.md)：当前状态、下一步和文档放置规则都在那里。用户限定只修驱动，主线是游戏性能追平原厂（TOTK 为主，兼顾 LOR）：系统调频下 TOTK 已持平，GPU 锁同一频率时仍慢约 1.16 倍。构建和测试流程见 [BUILD_AND_TEST.md](tools/docs/BUILD_AND_TEST.md)，开关见 [KNOBS.md](tools/docs/KNOBS.md)。

## 目录

| 路径 | 内容 |
| --- | --- |
| `driver/` | Mesa/PanVK 驱动源码，原 `/root/mali-panvk` |
| `tools/` | G2 诊断、测试、捕获与发布物，原 `/root/mali-g2-backend` |
| `references/eden/` | Eden Optimized 相关只读源码摘录 |
| `references/eden-upstream/` | Eden 上游渲染器源码（不纳入 Git） |
| `references/malibridge/` | Vulkan Headers 与 MaliBridge 外部参考，不纳入 Git |
| `toolchain/` | 旧 PRoot 环境的 Meson、Android 依赖和编译工具，不纳入 Git，已于 2026-12-01 删除；重建方法见 [archive/BUILD_AND_TEST-PROOT.md](tools/docs/archive/BUILD_AND_TEST-PROOT.md#从零重建-proot-环境) |

开发环境是 Windows 工作树 + WSL2 构建 + adb / Resilio Sync 连平板（2026-12-07 起）。设备端脚本在 `tools/device/`，每次实验的测试链在 `tools/device/chains/`。

## 工作区约定

- 驱动构建输出只放在 `driver/build-*`（WSL clone 里）；`tools/wsl-build.sh` 的产物在 `tools/work/builds/`。
- 诊断工具构建输出只放在 `tools/build/`，临时日志和 trace 只放在 `tools/work/`。
- 发布驱动保存在 `tools/artifacts/`；只有交付给 Android 应用的 ZIP 才复制到公共 Download。

Policy marker: biblioklept
