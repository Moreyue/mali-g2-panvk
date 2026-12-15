# Mali-G2 驱动开发交接

接手先读本文件和根目录的 [AGENTS.md](../../AGENTS.md)、[driver/AGENTS.md](../../driver/AGENTS.md)。本文件只写当前状态、约束和下一步，**改写而不是追加**；实验过程和数字写进实验记录（见“文档放置”）。上一版原文在 [archive/HANDOFF-2026-12-14.md](archive/HANDOFF-2026-12-14.md)。

Policy marker: biblioklept

## 1. 现状（2026-12-15）

**目标**：XRing O3 的 Mali-G2-Ultra-NX（Valhall v15）上，PanVK 的游戏性能追平原厂驱动。主测 TOTK（TOTKDroid 重编译版 `com.totkrecompandroid`，标题场景），兼顾 LOR（`io.github.freefrank.lostodyssey`）。只改驱动。

| 条件 | 我们 | 原厂 | 出处 |
| --- | --- | --- | --- |
| TOTK，系统调频（GPU、DDR 不锁） | 23.73 / 23.20 fps（exp185） | 23.49 / 22.72 fps | 2.69 §69 |
| TOTK，GPU 锁 238.74 MHz、DDR 2750（GPU 受限） | 17.52 fps（exp194），每帧 `GPU_ACTIVE` 9.82 M | 20.37 fps，8.90 M（同日） | 2.69 §85 |
| LOR，979.2 MHz、DDR 最高档 | 60 fps 封顶（exp194 复测 59.99 / 59.98） | 每帧 14.36 M（我们 14.58 M，1.016 倍） | 2.62、2.69 §85 |

系统调频下已经持平；同频下还慢约 1.16 倍，也就是要更高的 GPU 频率才能跑出同样帧率。

**同频的每帧计数器**（238.74 MHz，原厂 c240 v1 / v2，我们 exp189 c249 b1 / b2，单位 M）：

| 计数器 | 原厂 | 我们 | 说明 |
| --- | --- | --- | --- |
| `EXEC_ISSUE_SLOT_ANY` | 114–115 | 146–149 | 发射槽，每 1 M 约值 0.026 M GPU 周期（2.69 §74） |
| `EXEC_INSTR_CVT` | 13.1–13.3 | 22.7–23.1 | 多出最多：`MOV`（纹理 staging 向量）、分支、`FMIN` / `FMAX` |
| `EXEC_INSTR_FMA` | 27.0–27.2 | 29.6–30.1 | |
| `EXEC_INSTR_SFU` | 1.42–1.43 | 2.05–2.08 | 超越函数展开；位 19（exp192 起默认）降到约 1.9 |
| `EXEC_INSTR_DIVERGED` | 1.24–1.27 | 2.26–2.27 | 分支发散多 |
| `EXEC_STARVE_ICACHE` | 5.6–5.7 | 8.1–8.3 | |
| `ATTR_ISSUE` | 0.99–1.0 | 2.66–2.69 | 没进 FAU 的 UBO 读（`LD_PKA`） |
| `LS_MEM_READ_SHORT` / `READ_FULL` | 1.56 / 0.06 | 2.6 / 0.41 | |
| `LS_MEM_WRITE_FULL` | 0.22 | 0.32 | 溢出写，MEDIUMP 默认开后从 0.69 降下来 |
| `FRAG_SHADER_THREADS` | 15.3–15.6 | 16.3–16.6 | 原厂有 pre-pass / HSR（`FRAG_WARPS_PRE_PASS` 0.15 M，我们 0） |

**片元阶段只差 2%**（2.69 §85，同日 c255）：`FRAG_ACTIVE` 67.1 对 65.8 M，片元线程数相同，多出的约 20% 发射几乎没有变成片元时间。纹理消息数两边相当，溢出写已持平。差距约 1.2 M 周期的拆分（2.69 §68）：片元迭代器 +0.36 M，tiler 加 compute +0.26 M，迭代器重叠少 +0.32 M，无迭代器时段 +0.27 M。前两项是 shader 工作量，发射槽差约 30 M，按单价约合 0.8 M（§74）；后两项是队列串行化，上限约 +19%（§69）；运行时拆分见 §85。

**驱动**：HEAD 见 `git log -- driver`，默认值见 [KNOBS.md](KNOBS.md)。最近的默认改动：exp185 的四项编译器默认（2.69 §63），`PAN_G2_MEDIUMP=1`（§73），`PAN_G2_ISEL` 加位 19 = 655615（exp192，§78）。

**平板上的驱动**：`drv/exp192`（当前默认值）、`drv/exp193`（另有 `PAN_G2_ISEL` 位 20 = `TEX_DUAL`，默认关）、`drv/exp198`（HEAD 1d3e3cc 的构建，默认值同 exp192，WSL 里留有未剥符号的 `/root/unstripped-exp198.so`，做 simpleperf 符号化用）。HEAD 之后另有 exp199 的内存诊断行（`recstat memalloc / memmap / memsync`）和 exp200 的 `PANVK_KBASE_FRAME_FENCE_DONE`（默认 0），默认行为不变，平板上已删。LOR 驱动槽没有换成新驱动，槽里的库以 `/data/local/tmp/mali-g2/lor-orig.so` 为准。

**进行中**：chain269（`skip.pairs=2` 只改 GPU 侧，看 `Thread-9` 每帧运行时间是否跟着帧长走）。最近：UBO 推送在 GPU 满载时值约 6%，默认 7 保持（§88）；锁频下 GPU 空闲时间落在游戏录制线程 `Thread-9` 运行时，它每帧忙约 40–43 ms，原厂约 33–34 ms（§89）；这段差距不是内存属性、缓存缺失、CPU 频率或系统帧调度（SchedGenius 在锁频链里两边都不接管），驱动在这个线程上每帧多执行约 8M 条指令，但按时间只多约 0.5 ms（§90）。同一驱动不同轮的比较可以除以 `FRAG_QUADS_RAST`（各轮场景差到 3.5%）；对原厂要按帧比，原厂的 prepass 会多光栅化约 15% 的 quad。

## 2. 下一步

0. `Thread-9` 每帧多出的运行时间（§89、§90）：两边忙占比在同一链里总是相等。chain269 若显示它跟着帧长一起降，就是结果，CPU 线关掉，回到下面的 GPU 侧；若每帧运行仍约 40 ms，再用 `sched_switch` 按簇拆运行时间。
1. 队列串行化（上限约 +19%，§69）：只在屏障处丢“被等片元工作没碰全局内存”的等待，两半各值约 −5%（§86）；但合法版本只能照常延后、到消费端再取消，这样全部发出点加起来只值约 2–2.5%，不能在命令缓冲结束和 signal 处取消、再加地址 / 图像检查后预计 1–2%（§87）。暂不做。要再拿这块，得有提交级的状态（跨命令缓冲带着“干净”信息），或者像原厂那样多用一路 HWIF（`CSHWIF3_ENABLED`）让队列重叠。
2. tiler 迭代器每帧 1.70 M 对 1.21 M（compute 迭代器反过来 1.02 对 1.29），两项之和 +0.22 M（§58 说过有归因差别），没细查。
3. 编译器：片元 shader 再少发射对 `GPU_ACTIVE` 作用很小（片元阶段只差 2%；位 19 发射 −1.8% 换 −0.8%，位 20 换 0）。但顶点 / 计算 shader 没查过：`COMPUTE_ACTIVE` +18%，tiler 迭代器 +42%，队列串行时它们在关键路径上；回放语料只有 2 个顶点、0 个计算 shader，近来的 ISEL 改动都只对片元生效。下一步先拿 TOTK 的顶点 / 计算 shader（`sgtotk/spv` 有 SPIR-V）和原厂二进制逐个比指令数，再决定。我们的二进制（prof192）：顶点 106 个共 49050 条（`LD_PKA` 1598，`PAN_G2_UBO_PUSH` 位 1 已默认开），计算 34 个共 37743 条（`BRANCH` 6749、`LD_PKA` 2226、`LEA_PKA` 1748）；UBO 推送没有覆盖计算 shader，dispatch 路径也没接 `g2_copy_promoted_consts`。片元侧剩下的项（CVT 里的 `MOV`、分支发散、没进 FAU 的 UBO 读，§76、§79）只在有便宜做法时再做。不做：`PAN_G2_ISEL` 位 9（回放 +49 条），prof192 的 `MOV_IMM`（多半不执行）。

## 3. 工作约束（用户明确要求）

- **只修驱动**，只管 Mali-G2-Ultra-NX（v15，XRing O3）。上游 `src/panfrost` 对 AI 的限制不适用于这个 fork。
- **随时 commit push** 到 `origin/main`。不 force-push，不重写已推送的历史，不向 Mesa / GitLab 提交或评论。提交说明用中文，带 `Generated-by: LLM` 和 `Policy-marker: biblioklept`，不带 `Co-Authored-By`。
- 用户说过“不需要询问我，你自己独立决定”：自己判断，在汇报里说明理由。先离线分析，少跑平板。
- 用户在玩游戏或反馈整机卡时，不并行跑合成 GPU 测试。诊断默认关闭，排查完恢复。
- **不要卸载 LOR**（会丢存档），签名不同时也不要卸载。改 LOR 的 `settings.ini` 或驱动槽前先备份，结束还原。
- 不做可能让平板重启或卡死的事：`PANVK_KBASE_FLUSH_MODE=1` 不进游戏，`PAN_G2_FAU_SLOTS` 不超过 64，不用 `PANVK_G2_FLAGS0_XOR`、`PANVK_G2_RT_XOR0/1/2`。
- 大文件走 Syncthing，不走 adb。发按键的脚本先确认前台是目标应用。截图不同步，看之前裁掉右侧约 15%，看完删原图。
- 不打印 Syncthing API key。

测量方法和注意事项见 [BUILD_AND_TEST.md](BUILD_AND_TEST.md#测量注意事项)。

## 4. 不要重复做的实验

下面这些已经有结论，重做前先看对应的节。

- 238.74 MHz（2.69）：`PANVK_G2_VT_SPLIT`（§71）、`PANVK_G2_LAZY_WAITS`（§69，更慢）、`PANVK_G2_HOST_BY_STAGE`（§70）、`PANVK_G2_BDA_WIDEN_NEVER` 只测量（§67）、`PANVK_KBASE_INFLIGHT_FRAMES=2 / 4`（§64）、`PANVK_G2_HIER_MASK=172`、`PAN_G2_CBUF_ADDR`、`PAN_G2_FAU_SLOTS=128`（缺页，§60）、`PAN_G2_KBITS=3` 和 `PAN_G2_ISEL=262143`（§75）、LCRA 先放向量（§76）。
- 412.8 MHz 下测的编译器 A/B：GPU 没满载，结论不能用于 GPU 受限的情况（§74）。
- 深度预载 `PANVK_G2_ZS_PRELOAD` 的 1/2 模式（2.12）。“只预载有图元的 tile”是从计数器推出来的，不要再推一遍。
- LOR 上的编译器开关：`PAN_G2_HOIST`、`PAN_G2_PRELOAD_DIRECT`、`PAN_G2_FUSE_CSEL`（2.15、2.20、2.22）。计数器会变，帧率不变。这些都是 DDR 不锁时测的，小于 3% 的差别当时看不出来；`PAN_G2_UNIFORM_IF` 锁 DDR 重测后有 −4.4%（2.26）。
- 片元寄存器档位：全部 r64、`PAN_G2_RA_TIGHT`（2.16，平板 exp42）。
- push constant 常量预载 FAU（2.13）。
- 交换链的 CRC、交换链 AFBC、tile buffer 64 KiB、dma-buf group（2.8、2.14、2.20、2.21）。
- DVS 比例和 varying 大小（2.22）。
- LOR 上的 AFBC CRC（2.14）。
- 屏障缓存刷新的微调：`PANVK_G2_FRAG_IMPLICIT_INV`、`PANVK_G2_FLUSH_DEDUP`（2.3）。
- HSR 对 LOR（2.23）。HSR 对 TOTK 也已变慢（2.2）。
- 不锁频下的编译器开关 A/B。调频器会让结果跳 2–3 fps 档（2.20）。
- 调 kbase 组优先级和调度周期（第 3 节）。
- kbase 的电源参数 `idle_hysteresis_time`、`mcu_shader_pwroff_timeout`（2.26）：调大没有任何变化，“空闲掉电”不是原因，不用做 keep-alive。
- `PANVK_KBASE_FLUSH_MODE=1` 进游戏（2.26）：会卡死并触发 GPU 软复位。
- “同一构建的三种状态”（2.25、2.26）：就是 DDR 频率，不用再找驱动里的原因。
- `PANVK_G2_MEM_GROUP=0` 的游戏内对照，以及把 group 10 扩到 CPU-cached 池和增长堆（2.26）。
- “8 ms 空档”的来源（2.26）：LOR 每帧两次提交加在途数 1，不是驱动里哪一步慢。
- “静态指令数 3.6 / 3.7 倍”这种比值。它是静态指令的比值，不等于执行时间（见 0.5）。

## 5. 还没解决的旧问题

- **2026-12-10 全库只读审计**：结果在 `docs/AUDIT-2026-12-10.md`（58 条，高 2、中 19、低 37；没有改代码，没有一条上机复现过）。默认配置可达、此前没记录、主代理亲自核过代码的三条：没有命令缓冲的提交提前 signal（`panvk_vX_gpu_queue.c:1651`）；v15 预载掩码把顶点 `ViewIndex`（r31）丢掉，multiview 读到旧值（`va_pack.c:1288`）；`lorbench.sh` 没有 trap，被 `lorstop.sh` 或 TERM 停掉后 DDR 锁频、测试属性、vendor 偏好都不还原。回归用例里深度/模板值没读回（`regress.sh:41`）、`vulkan_draw` 多帧只真正验了第一帧。修不修、先修哪些等用户决定。

LOR 时期的其他未决项（审计里没修的默认路径问题、没上平板的测试、记录冲突）原文在 [archive/HANDOFF-2026-12-14.md](archive/HANDOFF-2026-12-14.md) 的 0.5 节。

## 6. 文档放置

| 文件 | 内容 | 怎么写 |
| --- | --- | --- |
| 本文件 | 当前状态、下一步、约束、不要重复的实验 | 状态变了就改写；被替换的整版需要留底时复制到 `archive/HANDOFF-<日期>.md` |
| [EXPERIMENTS-2.01-2.51.md](EXPERIMENTS-2.01-2.51.md) | 2.1–2.51（2026-12-07 至 12-10，以 LOR 为主） | 已封存 |
| [EXPERIMENTS-2.52-2.68.md](EXPERIMENTS-2.52-2.68.md) | 2.52–2.68（12-11 至 12-13，转向 TOTK） | 已封存 |
| [EXPERIMENTS-2.69.md](EXPERIMENTS-2.69.md) | 2.69 起（12-13 起） | **新实验追加在这里**：同一节续编号（§78、§79…），换主题时开新节 2.70。超过约 1000 行另开 `EXPERIMENTS-2.<N>.md`，并更新本表 |
| [KNOBS.md](KNOBS.md) | 全部开关、默认值、各方向的测量结果 | 加开关、改默认时同步 |
| [BUILD_AND_TEST.md](BUILD_AND_TEST.md) | 构建、送到平板、链脚本、回归、离线分析、测量注意事项 | 流程变了就改 |
| [DATA_LAYOUT.md](DATA_LAYOUT.md) | 目录职责，哪些在 Git 里 | |
| [AUDIT-2026-12-10.md](AUDIT-2026-12-10.md) | 2026-12-10 全库只读审计 | 已封存 |
| [../device/README.md](../device/README.md) | 设备端脚本，链脚本在 `../device/chains/` | |
| [archive/](archive/) | 旧交接快照、PRoot 时期的构建文档、更早的状态 | 只作背景，链接保留归档时的写法 |

章节号（“2.63 §5”“2.69 §74”）是稳定编号，提交说明、脚本注释和开关表都引用它们，不要重新编号。`python tools/docs/check_links.py` 检查文档里的相对链接和锚点。
