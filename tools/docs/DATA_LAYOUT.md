# 目录与数据约定

本文件中的相对路径以 `tools/` 为基准。接手入口是 [HANDOFF.md](HANDOFF.md)，[archive/](archive/) 保存历史快照，[continuation.json](../continuation.json) 提供机器可读状态。

## 稳定内容

| 路径 | 内容 | Git 策略 |
| --- | --- | --- |
| 根目录 `*.c` / `*.py` | 诊断和测试源码（`vulkan_*.c`、`replay_nir.c`、`v15_disasm.py` 等） | 跟踪 |
| 根目录 `*.sh` | PC 端脚本：`wsl-build.sh` 出包，`st-send.sh`、`tablet-st-scan.sh` 经 Syncthing 送到平板 | 跟踪 |
| `docs/` | 交接、实验记录、开关、构建和数据说明 | 跟踪 |
| `device/` | 设备端 shell 脚本（adb 执行） | 跟踪 |
| `device/chains/` | 每次实验的测试链 `chainN.sh`（2026-12-13 起的 chain233–） | 跟踪 |
| `analysis/` | 计数器和指令构成的离线分析（`perframe.py`、`busy.py`、`unitsrc.py`、`movsrc.py`） | 跟踪 |
| `isa/` | v14/v15 ISA 定义 | 跟踪 |
| `fixtures/` | 固定输入、基准输出、验证报告 | 选择性跟踪 |

## 大型或可重建内容

| 路径 | 内容 | Git 策略 |
| --- | --- | --- |
| `build/bin/` | 本机和 Android 辅助程序 | 忽略，可重建 |
| `build/obj/` | 中间对象 | 忽略，可重建 |
| `build/shaders/` | 生成的 SPIR-V | 忽略，可重建 |
| `build/generated/` | 代码生成器输出 | 忽略，可重建 |
| `work/builds/<标签>/` | `wsl-build.sh` 的产物：驱动库、ZIP、补丁 | 忽略，按需保留 |
| `work/lor-if104/sgtotk/` | TOTK 的链结果（`cN/` 计数器 JSON）、回放语料（`nir/`、`spv/`） | 忽略，保留（实验记录引用这些路径） |
| `work/lor-if104/`、`work/` 其余 | 更早的链脚本（chain232 及以前）、分析脚本、原始数据 | 忽略，保留 |
| `work/logs/` | 构建和诊断日志 | 忽略，按需保留 |
| `work/traces/` | ioctl/Vulkan 临时 trace | 忽略，按需保留 |
| `work/research/` | 历史二进制与分析输出 | 忽略，保留但不作为发布物 |
| `references/` | 外部源码和 Android 参考实现 | 忽略，可重新获取 |
| `artifacts/` | 每个 test 版本的驱动与元数据 | 忽略，不应覆盖 |

## 发布规则

这些规则管交给用户日常用的包。实验构建（`work/builds/exp*`，`wsl-build.sh` 可以带未提交的改动）只用于平板 A/B，不算发布物。

1. 驱动源码必须先提交，再构建，以保证 Mesa Git SHA 和 cache UUID 对应正确提交。
2. 新版本使用独立的 `artifacts/testN/` 或带 SHA 的版本目录，不覆盖旧版本；现有 test45–test74。
3. ZIP 使用新的文件名，经 Syncthing（`st-send.sh`）或 `adb push` 放到平板。
4. 发布前校验 ZIP CRC、库 SHA-256、成员列表和 `RUNPATH`。
5. 诊断版本必须明确标记，不能称为已修复版本。

## 保留原则

同一工作区接手时保留 `artifacts/`、`work/`、构建目录和工具链；这些被忽略的文件不会随 Git clone 或 push 传递。包、符号、配置备份和原始设备日志是否存在，要区分“同一工作区仍在”和“远端源码中可取得”。驱动二进制、符号以及具体证据的哈希以对应 `fixtures/testN-build.json` 等 manifest 为准。

2026-10-30 按用户要求清理过期数据：

- Git 中删除 test29–test44 结果（test44 合成 fence 证据保留）、eden/panvk/vi32/nir 等旧记录，以及诊断设施专用测试 `test_diagnostics.py`、`test_monitor.py`、`test_log_capture.py`、`driver_monitor.py`、`log_redirect_hook.c`；需要时从 Git 历史取回。`fixtures/` 现只保留测试输入（shader、ASTC 参考）和 test45/test46 报告。
- 本地删除 `captures/`、`legacy/`、`work/eden-test8`–`eden-test44`、`work/eden-perf38`–`perf47`、`artifacts/test1`–`test44` 及其符号，不可恢复。保留 test45/test46 包与符号、`work/eden-test45`、`eden-test46`、`eden-perf48`、`eden-perf49`。
- archive/ 与 BUILD_AND_TEST.md 中指向上述旧文件的链接只作历史说明。

2026-11-25 迁移到 Windows + adb：当时要从旧环境带走的本地数据见 [archive/BUILD_AND_TEST-PROOT.md](archive/BUILD_AND_TEST-PROOT.md#61-什么在-git-里什么不在)。2026-12-14 把强制加进 `work/` 的 chain233–250 移到 `device/chains/`，计数器分析脚本移到 `analysis/`。

Policy marker: biblioklept
