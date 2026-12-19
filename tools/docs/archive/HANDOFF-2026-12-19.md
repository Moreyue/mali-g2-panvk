# Mali-G2 驱动开发交接

接手先读本文件和根目录的 [AGENTS.md](../../AGENTS.md)、[driver/AGENTS.md](../../driver/AGENTS.md)。本文件只写当前状态、约束和下一步，**改写而不是追加**；实验过程和数字写进实验记录（见“文档放置”）。上一版原文在 [archive/HANDOFF-2026-12-14.md](archive/HANDOFF-2026-12-14.md)。

Policy marker: biblioklept

## 1. 现状（2026-12-19）

**目标**：XRing O3 的 Mali-G2-Ultra-NX（Valhall v15）上，PanVK 的游戏性能追平原厂驱动。主测 TOTK（TOTKDroid 重编译版 `com.totkrecompandroid`，标题场景），兼顾 LOR（`io.github.freefrank.lostodyssey`）。只改驱动。

| 条件 | 我们 | 原厂 | 出处 |
| --- | --- | --- | --- |
| TOTK，系统调频（GPU、DDR 不锁） | 23.53 fps（exp236，3 轮） | 23.08 fps（同日） | 2.69 §132 |
| TOTK，GPU 锁 238.74 MHz、DDR 2750（GPU 受限） | 19.95 fps（exp236），每三角形 `GPU_ACTIVE` 26.48 | 20.92 fps，25.34（同日） | 2.69 §132 |
| TOTK，GPU 锁 412.8 MHz、DDR 2750 | 25.45 fps（exp236），32.27 | 25.43 fps，31.17（同日） | 2.69 §132 |
| LOR，979.2 MHz、DDR 最高档，`frame_rate=120`、`vsync=0` | 每千三角形 `GPU_ACTIVE` 43652（exp221，−2.9%），61.1 fps | 44942（同日），61.0 fps；两边都没跑满 GPU | 2.69 §129 |
| LOR，系统调频，`frame_rate=120`、`vsync=1` | 58.83 fps（exp209） | 58.82 fps（同日） | 2.69 §113 |

系统调频和 412.8 MHz 下帧率持平，238.74 MHz 下慢 4.6%；同频下每三角形 `GPU_ACTIVE` 多 4.5%（238.74 MHz）和 3.5%（412.8 MHz），exp221 时是 8.9% 和 7.5%。片元迭代器时间持平（+0.4%），tiler 迭代器多 55%（其中空转约占六成）。LOR 系统调频那一行还是 exp209。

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

**驱动**：HEAD 见 `git log -- driver`，默认值见 [KNOBS.md](KNOBS.md)。最近的默认改动：exp185 的四项编译器默认（2.69 §63），`PAN_G2_MEDIUMP=1`（§73），`PAN_G2_ISEL` 加位 19 = 655615（exp192，§78），exp209 的五项（`FINISH_NOFLUSH`、`PROMO_REUSE`、`IDVS_STORE_POS`、`UBO_PUSH=23`、`PAN_G2_ISEL=3899647`，§108、§109，每三角形 `GPU_ACTIVE` −1.5 到 −1.9%），exp221 的 varying 打包加长顶点 shader 提前着色（`PAN_G2_LINK_VARY=2`、`PANVK_G2_EARLY_VS=8192`，§125、§126，每三角形 `GPU_ACTIVE` TOTK −2.0%、LOR −4.0%），exp236 的 `PANVK_G2_VT_TRACK=2`（顶点队列只在碰到前面写过的内存时才等，§132，TOTK 238.74 MHz 每三角形 −4.1%、+7.6% fps，LOR 不变）。LOR 的表还是 exp209。

**平板上的驱动**：`drv/` 下有 exp120、128、177、178、192、193、198、202–221、224–237 和 `vsnap`（`vsnapdrv`），每个 18 MB；当前推荐 `drv/exp236`（md5 86d28174…）；exp220 会让 LOR 崩，不要用。LOR 驱动槽没有换成新驱动，槽里的库以 `/data/local/tmp/mali-g2/lor-orig.so` 为准。

**进行中**：`PANVK_G2_VT_TRACK` 剩下的等待几乎都在命令缓冲的开头（不知道更早的工作写了什么）和结尾。chain326（exp237，位 2、3 只用于定价）量这两处各值多少；全部不等的上限约再少 4 个百分点（chain322）。值得做的话，提交时由 CPU 比较前一个命令缓冲留下的写入和后一个的访问，冲突时才在中间插一段录好的屏障（设计见 §132）。`LD/ST_CHECKED`（§115）、if 摊平上限（§117）和组内队列优先级（§118）已关闭。

## 2. 下一步

剩余差距每千三角形约 1,100 周期，同频下 3.5%–4.5%（§132），不随频率变大，所以不开内存延迟这条线。分法见 `gapsplit.py`。先做完“进行中”那一项。

1. 编译器里 if 摊平上限（§117）、分支 reconverge（§116）、带检查的访问（§115）都试过，没有收益；不要再从静态差别出发挑编译器改动，先用运行时计数确认它在热路径上。
2. 组内队列优先级没有作用（§118），属性读取提前没有意义（§115 b）。
3. 已估价、不做的：pilot（顶点侧上限约 2.4%、实际更少，§130；片元侧静态估算约 1.5%、上限 3.6%，要新写 GPU 预计算流程）、编译选项（§119–§122）、每个 draw 单独的栈描述符（§124，0）。缓冲拷贝单独一个硬件队列没有定价，改动大（§121）。
   - 原厂每线程寄存器有 16 到 96 六档，我们只有 32 / 48 / 64（§123）。片元声明升到 64 只慢 2.4%，所以 16 档推测收益更小，要改预载和 blend 的寄存器约定；先不做（§124）。
   - tiler 迭代器空转（每帧约 39 万，原厂多约 33 万的差距）约一半来自 varying 超过 80 字节的 draw，硬件不对它们做延迟着色（§125）。exp221 的收益在片元，TOTK 的空转没有减少（§126）；让长顶点 shader 也能延迟而不拖慢片元，缩短其中占一半顶点的 `228aa496` 已上机量过，只有 −0.2%（§130）。
   - 长顶点 shader 的 varying 段比原厂整份主程序还长，差出来的部分约七成是没有提到每个 draw 一次（pilot）的 uniform 计算和 UBO 读。重新定价后不做：整帧上限约 2.4%（§128、§130）。noperspective 的 W 读回上限只有 −0.2%，也已关闭（§130）。
   - 每个 pass 的 GPU 固定开销已和原厂一样（§120）；录制 CPU 时间多约 65%，锁频下不影响帧率（§91），不作为主线。再动手前先用 `PANVK_G2_SKIP_CLASS`、`PANVK_G2_SKIP_VS_HASH` 这类开关上机定价。
4. 原厂 shader 二进制在 `tools/work/vsnap290`（chain290，本地、不进 git），用 `vshader.py` 看；小用例可以用 `BUFBENCH_DUMP` 加 `mbs.py` 直接对比两边对同一个 shader 的编译结果。
5. 片元 shader 再少发射作用很小（片元阶段只差 2%）。剩下的项（CVT 里的 `MOV`、分支发散、没进 FAU 的 UBO 读，§76、§79）只在有便宜做法时再做。静态加权构成不能用来排优先级（§107）。不做：`PAN_G2_ISEL` 位 9（回放 +49 条），prof192 的 `MOV_IMM`（多半不执行）。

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

- 238.74 MHz（2.69）：`PAN_G2_UBO_PUSH` 位 4 / 5（§103、§115）、`PAN_G2_ISEL` 位 22（分支基准，§116）、`PANVK_G2_VT_SPLIT`（§71）、`PANVK_G2_LAZY_WAITS`（§69，更慢）、`PANVK_G2_HOST_BY_STAGE`（§70）、`PANVK_G2_BDA_WIDEN_NEVER` 只测量（§67）、`PANVK_KBASE_INFLIGHT_FRAMES=2 / 4`（§64）、`PANVK_G2_HIER_MASK=172`、`PAN_G2_CBUF_ADDR`、`PAN_G2_FAU_SLOTS=128`（缺页，§60）、`PAN_G2_KBITS=3` 和 `PAN_G2_ISEL=262143`（§75）、LCRA 先放向量（§76）。
- 412.8 MHz 下测的编译器 A/B：GPU 没满载，结论不能用于 GPU 受限的情况（§74）。
- 深度预载 `PANVK_G2_ZS_PRELOAD` 的 1/2 模式（2.12）。“只预载有图元的 tile”是从计数器推出来的，不要再推一遍。
- LOR 上的编译器开关：`PAN_G2_HOIST`、`PAN_G2_PRELOAD_DIRECT`、`PAN_G2_FUSE_CSEL`（2.15、2.20、2.22）。计数器会变，帧率不变。这些都是 DDR 不锁时测的，小于 3% 的差别当时看不出来；`PAN_G2_UNIFORM_IF` 锁 DDR 重测后有 −4.4%（2.26）。
- 片元寄存器档位：全部 r64、`PAN_G2_RA_TIGHT`（2.16，平板 exp42）。
- push constant 常量预载 FAU（2.13）。
- 交换链的 CRC、交换链 AFBC、tile buffer 64 KiB、dma-buf group（2.8、2.14、2.20、2.21）。
- DVS 比例和 varying 大小：`EARLY_VS` 的门槛 2 / 4 / 8 / 16 KiB 已扫过（§126）；旧的 `LINK_VARY=1`、`VARY_NOFS`（2.22、§111）。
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
