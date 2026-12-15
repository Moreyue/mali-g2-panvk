# Mali-G2 驱动开发交接（2026-12-09 整理，迁移到 Windows + adb）

接手先读本文件、根目录 [AGENTS.md](../../AGENTS.md) 和 [driver/AGENTS.md](../../driver/AGENTS.md)。构建命令和回归测试的参数见 [BUILD_AND_TEST.md](BUILD_AND_TEST.md)，设备端脚本见 [../device/README.md](../device/README.md)。旧的交接和历史记录已移到 [archive/](archive/)，那些内容只作背景，不是操作清单。

Policy marker: biblioklept

**整理说明（2026-12-09）**：整理前的完整原文逐字节保存在 [archive/HANDOFF-2026-12-09.md](archive/HANDOFF-2026-12-09.md)，其中的相对链接以 `tools/docs/` 为基准。2.1–2.22 的完整早期记录可查快照里的同编号章节。

## 0. 结论速查

接手先看这一节。最新的驱动结论见 2.69（AFBC 交换链、写内存 shader 的 UBO 预载），再看 2.67、2.68。O3 的 TOTK 排查从 [2.65](EXPERIMENTS-2.52-2.68.md#265-2026-12-12-turnip-对照与-o3-的-cpu-拷贝路径) 和 [第 4 节](#4-下一步) 开始，tile 写回的离线结果见 2.66。

### 0.1 现状

| 项目 | 值 |
| --- | --- |
| 驱动源码 | 以 `git log -- driver` 为准。本次核对见 2.69：默认 `PANVK_G2_IRD=59`、`PANVK_G2_EMPTY_CLEAR=2`、`PANVK_G2_ANB_CRC=1`、`PAN_G2_UBO_PUSH=7`、`PANVK_G2_WSI_AFBC=1`、`PAN_G2_AFBC_R32=5`、`PAN_G2_AFBC_YTR=1`。TOTK 标题场景每三角形 `GPU_ACTIVE` 约为原厂 1.13 倍（34.5–34.9 对原厂 30.4–30.8，412.8 MHz、DDR 2750）；2.69 开始时约 1.27 倍（chain188 / 191，DDR 2750，同链原厂；chain192 的 35.92 对照 c191 的原厂） |
| 日常包 | 平板 LOR 的驱动槽是 exp167（2.69，md5 `f352208b…`），上一个 exp165 在 `/data/local/tmp/mali-g2/lor-exp165.so`，exp164 在 `lor-exp164.so`，exp161 在 `lor-exp161.so`，exp159 在 `lor-exp159.so`，exp156 在 `lor-exp156.so`，再往前 exp154 在 `lor-exp154.so`、exp153 在 `lor-exp153.so`、exp128 在 `lor-exp128.so`，回退时 `cat` 回槽里的 `libvulkan_panfrost.so` 并同步 `lor-orig.so`（2.67）。以下为旧记录：文档里没有写 HEAD 对应的推荐包。test74（`cbb43fc`，`tools/artifacts/test74/`）的默认行为等同 test68 `flagsonly`（`647ee73`）。**2.5 和 2.11 之后多项默认已经改变（见 0.3），test68 和 test74 都不代表当前 HEAD 的默认行为。当前日常包待用户指定。** |
| 设备属性 | `debug.mesa.panvk.g2.diagnostics=0`、`kbase.max.inflight` 不设（默认 2，2.54）、`kbase.group.priority=-1`、`g2.vt.no.frag.wait=0`。残留的 `debug.mesa.panvk.debug=sync` 只在诊断开启时才生效 |
| 当前 A/B 状态 | 文档中没有记录进行中的 A/B。平板回来的检查单见 2.18，第 1、4 步已完成（2.20），其余见第 4 节 |

### 0.2 关键数字

LOR 同场景，主要对比 979.2 MHz 锁频（2.14、2.20）：

| 指标 | 我们 | 原厂 | 出处 |
| --- | --- | --- | --- |
| 帧率 | 26–30 fps（慢/快两种状态 27 / 30，2.20） | 59.7 fps（2.14），59.07 / 59.61（2.20） | 2.14、2.20 |
| 每帧 GPU_ACTIVE | 26.2 M 周期（26.7 ms） | 16.4 M 周期 | 2.14 |
| 每帧 ITER_FRAG_ACTIVE | 25 M | 15 M | 2.22 |

**最重要的两条（2.24、2.25）**：(1) LOR 自带的环境光遮蔽（用户设置 `ambient_occlusion=1`）每帧花我们 5.0 M 个 GPU 周期，原厂只花 1.74 M；真正关掉它是 26.9 → 31.5 fps（2.24 写的 48.5 fps 不对，那次连呈现 shader 一起丢了）。(2) 关 AO 以后差得更多：我们 20.7 M、原厂 14.75 M 周期。`PAN_G2_GCM_VN=1`（默认 0）把 AO 的重复计算合并掉，每帧 GPU_ACTIVE 27.19 M → 24.93 M（−8.3%，三轮交替）；帧率三轮平均 27.2 → 29.0，单轮波动比这个差值大。

**2.26 更正上面的基线**：单轮之间 13–16% 的 GPU 时间波动来自 DDR 频率（系统自己调，和驱动无关）。把 DDR 锁在最高档（`LOR_DDR=1`）后，同场景 979 MHz、`PAN_G2_GCM_VN=4`：我们每帧 GPU_ACTIVE 20.8 M，原厂 14.36 M（1.45 倍）；不锁时两边分别是 21.5–24.8 M 和 16.5 M。此后的 A/B 都要锁 DDR。我们的 GPU 多数轮次只忙 68–70%（帧间隔 ≈ GPU 时间 + 约 10 ms），原厂 88–100%。

原厂对我们的每帧比值（2.14）：FRAG_ACTIVE 1.66 倍，ITER_FRAG_ACTIVE 1.6 倍，EXEC_ISSUE_SLOT_ANY（指令发射）2.06 倍，EXEC_STARVE_ICACHE 3.98 倍，EXEC_MSG_STALLED_LSC 7.3 倍，MCU_ACTIVE 6.25 倍，TILER_ACTIVE 2.4 倍，L2 外部读写 1.36 倍。

**2.27**：`GCM_VN=4` 加 `UNIFORM_IF=8` 时每帧 GPU_ACTIVE 19.83 M，原厂 14.36 M（1.38 倍）。再叠 `ZS_PRELOAD=1`（−4.8%）、`FUSE_CSEL=1`（−1.5%）、`TIB_SIZE=65536`（−1.2%）各有收益，这五个都还是默认关。LOR 自带的 AO 和呈现 shader 单独拿出来计时，开了前两个开关以后和原厂持平；剩下的差距在场景 pass（片元 17.8 对 12.9 M，tiler 3.0 对 1.57 M）。原厂每个管线带一段每个 draw 跑一次的 pilot 程序，把只依赖 uniform 的计算搬出主 shader，但它平均只有 44 条指令（主 shader 的约 7%），不是差距的主要来源。

其他条件：

- LOR 不锁频、关闭 ADPF：19.7 fps（2.20，exp57）。原厂同条件 59.4 fps。
- LOR 不锁频、`PANVK_G2_ADPF=60` 加 `PANVK_G2_ADPF_THREADS=6`：36.5 fps（2.20）。
- TOTK 同场（979 MHz，2.2）：原厂 28.57，我们 21.3。2.11 之后默认配置为 21.4–21.7（exp23）。

**2.55、2.56 的现状（2026-12-11，默认配置，不设属性）**：LOR 锁 979.2 MHz、DDR 最高档每帧 15.6 M 周期、60 fps，原厂 14.36 M（1.086 倍）。不锁频时系统的逐帧调频已经接管（2.56），GPU 定在 979 MHz，日常 54–59 fps（原厂 59；我们没有余量，系统把 DDR 放低时掉帧），拉通知栏 50–53 fps、界面和原厂一样。TOTK 标题场景不锁频 14.6 fps，原厂 22 fps；同一锁定频率下每帧 GPU 周期是原厂的 1.5–1.6 倍（2.57：412.8 MHz 21.7 对 27.7 fps），片元迭代器和无迭代器时段各占差距的约一半和四成。

**2.62 基线（2026-12-12，当时默认 `PANVK_G2_BARRIER_SB=3`、`PANVK_G2_IRD=27`）**：LOR 锁 979.2 MHz、DDR 最高档每帧 14.58 M 周期，原厂 14.36 M（**1.016 倍**；2.55 时 1.086 倍）。TOTK 标题场景 412.8 MHz、DDR 锁定每 quad `GPU_ACTIVE` 0.487，原厂 0.349（1.39 倍；这一节之前 0.531，1.52 倍），24.1 对 27.7 fps。LOR 剩下的差距全在片元迭代器；TOTK 是片元迭代器七成、tiler 两成。2.64 因旧数据问题把 IRD 改回 11，同轮 LOR 从 14.63 M 回到 15.32 M，TOTK 持平。

**2.63 基线（2026-12-12，`ea91cc8` 的三项默认值，均为当时的 `IRD=27`）**：TOTK 标题场景 412.8 MHz、DDR 锁定，每三角形 `GPU_ACTIVE` 30.28 / 30.79 对原厂 25.0–25.1（约 1.22 倍，旧默认 32.84 / 32.61），锁频 25.66 / 26.37 fps。系统调频下 chain151 的三项合计约 +30%，达到 21.34 / 20.49 fps，原厂 22.65 / 22.15。LOR 979.2 MHz、锁 DDR 仍在 60 fps 上限，`GPU_ACTIVE` +0.6% 到 +1.4%，SFU 指令多约 12%，原因未知（2.64）。TOTK 游戏线程 CPU 约 25 ms/帧，驱动在这条线程上约占 16%（约 4.4 ms/帧，2.63 §11）。

**2.28、2.29**（979 MHz、DDR 锁最高档、每帧 GPU_ACTIVE）：五个开关一起是 18.37 M，原厂 14.22 M（1.29 倍）；再加 `PAN_G2_BDA_PUSH=5` 是 17.07 M（1.20 倍）。差的 4.15 M 里阴影 1.35、AO 0.48、bloom 等后处理 0.49、其余 1.83。阴影一项按另一种换算是 2.4，其余相应是 0.8（2.29）。TOTK 锁 DDR 后默认配置和原厂在 2% 以内（28.46 对 28.97 fps，没有交替跑）。LOR 两种配置扣除 GPU 忙时各剩 5.6 和 10.5 ms。若保留这样的空档，GPU 成本追平原厂时约为 40–50 fps（2.30）。

优化方向一览（原 0.3）移到 [KNOBS.md](KNOBS.md)。

### 0.4 不要重复做的实验

下面这些已经有结论，重做前先看对应的节。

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

### 0.5 还没解决、还没试过

- **2026-12-10 全库只读审计**：结果在 `docs/AUDIT-2026-12-10.md`（58 条，高 2、中 19、低 37；没有改代码，没有一条上机复现过）。默认配置可达、此前没记录、主代理亲自核过代码的三条：没有命令缓冲的提交提前 signal（`panvk_vX_gpu_queue.c:1651`）；v15 预载掩码把顶点 `ViewIndex`（r31）丢掉，multiview 读到旧值（`va_pack.c:1288`）；`lorbench.sh` 没有 trap，被 `lorstop.sh` 或 TERM 停掉后 DDR 锁频、测试属性、vendor 偏好都不还原。回归用例里深度/模板值没读回（`regress.sh:41`）、`vulkan_draw` 多帧只真正验了第一帧。修不修、先修哪些等用户决定。
未解决的根因：

- **（2.29 更新）开关栈之后差距是 1.29 倍，其中阴影部分最集中（发射 2.7 倍、CVT 4.5 倍），打开阴影时多跑的片元 shader 还没有离线对过。外部纹理读偏多也没查清。** 以下是之前的记录：LOR 片元每线程指令数约为原厂 2 倍（CVT、SFU、LS 读），来源未定。静态指令只差 1.03 倍，差距在动态分支和每线程的常量读取（2.12、2.15、2.17）。下一步是把实际 UBO 值代入 `replay_nir` 看剩下什么（2.17）。
- 1920×1280 类 pass 是指令发射打满（2.17）。3408×2272 类 pass 是写侧 L2 停顿，原因是线性交换链目标（2.17、2.20）。“照常着色但丢弃写回”的测量还没做（2.17）。
- TOTK 的前端差距（CSHWIF0_WAIT_BLOCKED 等）还没查清（2.3）。vendor 的 FAU 预载机制已确认是 pilot 程序（2.27），我们还没有对应实现。
- 进游戏的输入（TOTK 标题菜单之后）还没解决（2.2）。
- exp26（把 Mesa 磁盘 shader 缓存放到应用目录）的结果在文档中没有记录（2.11 写“验证中”）。
- 2.2 中的 `grp2`、`ytr1` 变体名文档里没有定义。

2.18、2.19 的审计中没修、默认路径上的问题（只按代码阅读，没有运行验证；列表全文在快照的 2.18、2.19）：

- `panvk_DestroyImage` 等待 GPU 空闲没有超时（2.18）。
- kbase 有两处错误路径的泄漏，`MAX_INFLIGHT` 的等待不看超时返回值（2.18）。
- SHARED_SB 的计数器溢出、出错不上报、tiler OOM 时卡在 `SHARED_SB_DEC`（2.18）。
- 每个带 signal 的提交都先建内核 fence；等导入 sync file 时每 1 ms 轮询；`vkWaitSemaphores` 的 `WAIT_ANY` 空转（2.19）。
- 事件线程从 seqno 到位到 `csf_wait` 返回的延迟没有测过。在途数为 1 时它直接变成 GPU 空闲，平板回来值得量一次（2.19）。
- blend shader 从 r29 读 sample ID，但片元 shader 的寄存器分配没有保留它，寄存器用满时可能被覆盖。2.18 认为 `PAN_G2_PRELOAD_DIRECT` 模式下改为保留。默认路径是否要修，待定（2.18）。
- `PAN_G2_BDA_PUSH`：2.19 的旧值和分支外读取两个问题已修并有用例（2.37）。剩每个 draw 重新分配并拷贝；subpass 依赖代替屏障的写法没有覆盖。它是最大的一项已测收益（−7.1%，2.28），默认开不开等用户决定。
- `PANVK_G2_CRC_BPP=8` 打开后读变多的原因（2.29）。

没有上平板或没有覆盖的测试：

- `PAN_G2_PRELOAD_DIRECT`、`PAN_G2_FUSE_CSEL`：MSAA 加 blend shader、多 RT 没有测（2.20）。`CSEL.f32` 的结果是否正确没有明确记录（2.18）。alpha test 的记录没有（2.18）。
- `PANVK_G2_IRD` 乒乓测试、`PANVK_G2_TILER_MAX_CHUNKS=8` 下的 SHARED_SB 回归（2.18 检查单第 5 步）未做。
- `PANVK_G2_ANB_CRC=1`：平板上还没有真正建出 CRC 的应用跑过（2.21）。
- `PANVK_G2_WSI_AFBC=1`：LOR 上无效，其他应用未测（2.20）。
- 片元 shader 的 r64 测试里约 55% 的低档 warp 是 frame shader（预载），`PANVK_G2_FS_REGS_MIN` 没有覆盖到它（2.14、2.17）。

需要核实的记录冲突（已在正文中注明，未自行裁决）：

- TOTK 基准场景：2.2 写“标题菜单”，2.4 写“过场动画”。
- 静态指令比值：2.15 写“约 3.6 倍”，2.22 认为静态比值不能代表执行时间，原来的“3.7 倍”不成立。两处都不作为依据。
- `PANVK_G2_TIB_SIZE` 代码默认值为 0，文档写“默认 32 KiB”。按 2.14 的写法理解为“0 表示不覆盖”，未核对 `pan_props.c` 的 0 分支。

### 0.6 等用户决定

- `PANVK_G2_ADPF` 和 `PANVK_G2_ADPF_THREADS` 要不要默认开（2.20）。依据：LOR 不锁频 19.7 → 36.5 fps，9 分钟持续测试 20.31 → 35.76 fps，TOTK 无收益也无变差。这是调频策略，按文档约定要先问用户。
- 在途数：LOR 每帧提交两次（场景、呈现），在途数 1 时第二次提交要等第一次跑完，录制和 GPU 完全串行，GPU 只忙约 70%（2.26）。按 DDR 锁频后的 GPU 成本，重叠起来是 32 → 约 45 fps，但之前在途数 2 时安卓界面会卡。要不要再试（例如只按“帧”计数），由用户决定。**2026-12-12 更正**：按帧计数已实现为 `PANVK_KBASE_INFLIGHT_FRAMES`，`ea91cc8` 把默认改为 1（2.63）；本文没有记录用户对这组默认值的接受结果。
  - 2026-12-10 按现在的成本重算（979.2 MHz）：原厂 59 fps × 14.36 M = 每秒 847 M 周期，GPU 利用率约 86%；我们开关栈 i 加 guard 在 41.6–45.8 fps × 15.84 M，利用率 67–74%。帧时间约等于 GPU 段 16.2 ms 加 CPU 录制段约 6–8 ms。把每帧成本追平原厂（−1.5 M）只到约 44–48 fps；CPU 段和 GPU 段重叠起来按现在的成本就是约 60 fps。所以现在帧率上最大的一块是重叠，不是每帧成本。当初“在途数 2 界面会卡”是在每帧 26 M 周期（锁频下 GPU 一直满载）时观察到的；现在每帧 16 M，不锁频（上限 1593.6 MHz）时 60 fps 只占约六成，界面是否还卡没有重测。这是推算，没有上机验证；做不做仍由用户决定。
  - **2026-12-10 用户同意重测**（只是重测，默认值不动）。脚本：`work/lor-if104/chain-if104.sh`（配 `sgif-p2.sh`、`device/uijank.sh`），只过了 `sh -n`。
    - **只有两档**：1（默认）和 2。`-2`（带 signal 的提交只等上一个带 signal 的提交）对 LOR 等同于 1：LOR 每帧两次提交都带 signal（`work/lor-pass37.log` 的 `submitstat`：`per_s` 等于 `signalling_per_s`），第二次还是等同一帧的第一次。对每帧提交两次的 LOR，在途数 2 正好是“领先一帧”。
    - A 段：锁 979.2 MHz 加 DDR，抓计数器，两轮交替，得帧率、每帧 `GPU_ACTIVE`、利用率。
    - B 段：日常条件（不锁频），每档各跑不带和带界面负载两种。界面负载是采样窗口里拉 12 次通知栏（`lorbench` 新加的 `LOR_SAMPLE_HOOK`），读 `dumpsys gfxinfo com.android.systemui` 的掉帧比例和分位数；同一档带不带负载的帧率对比用来确认拉通知栏时游戏没有停渲染。参照：不开游戏时的界面（`ui-idle`）、原厂驱动跑游戏。
- 是否限制核数（`create_group` 的 `shader_core_count`），留给系统界面余量。这和“不再调参”的约定冲突，做之前先问用户（第 4 节）。
- 日常包：当前 HEAD 之后要用哪个构建作为日常包（0.1）。
- 测出收益的五个开关要不要默认开：`PAN_G2_GCM_VN=4`、`PAN_G2_UNIFORM_IF=8`、`PANVK_G2_ZS_PRELOAD=1`、`PAN_G2_FUSE_CSEL=1`、`PANVK_G2_TIB_SIZE=65536`。LOR 合计 −7.3%（相对前两个已开的基线；2.27、2.28）。TOTK 上前两个是中性（2.27），后三个没有在 TOTK 上锁 DDR 测过；`FUSE_CSEL` 的 MSAA、多 RT 用例没测（0.5）。
- LOR 应用自己设的 `MESA_SHADER_CACHE_MAX_SIZE=256M`：三种以上编译器配置交替时缓存会互相挤掉（2.27）。这是应用侧的设置。

## 1. 工作约束（用户明确要求）

- **只修驱动。** 目标只有 Mali-G2-Ultra-NX（Valhall v15，XRing O3）。上游 `src/panfrost` 对 AI 的限制不适用于这个 fork。
- **随时 commit push** 到 `origin/main`（`https://github.com/freefrank/mali-g2-panvk.git`）。不要 force-push，不要重写已推送的历史，不要向 Mesa/GitLab 提交或评论。提交标题优先用用户原话，正文带 `Generated-by: LLM` 和 `Policy-marker: biblioklept`。
- **性能是主线。** 原来这里写着“不要再调在途数、组优先级、按帧限流这类参数，直接攻 3 倍差距”。2026-12-10 用户同意重测在途数，随后说“不需要询问我，你自己独立决定”；2026-12-11 重测后在途数默认值改成了 2（2.53、2.54），这是 Claude 自己的判断，改回去设 `debug.mesa.panvk.kbase.max.inflight=1`。组优先级重测过，没用（2.53）；按帧限流（`-2`）对 LOR 等同于 1，没再动。
- 用户在玩游戏或反馈整机卡时，不要并行跑合成 GPU 测试。
- 诊断默认关闭，排查完要恢复。
- LOR 诊断 APK 不要卸载重装，否则会丢私有数据和存档。
- 测帧率必须同一天、同一位置先测基线，用 LOR 日志里的 `frame=` 算平均值，不要目测。同一个驱动在不同日子能差 40%。

### 1.1 测量注意事项（集中）

这些是踩过的坑。每次 A/B 之前先过一遍。

- **同一天、同一位置先测基线，轮换 A/B 顺序。** 轮次先后会带来 1–2 fps 的偏差，先跑的那一轮偏快（2.14、2.13）。判断收益时以每帧计数器为主，帧率为辅（2.14）。
- **先预热，再看 skipped 和 building。** pipeline 和 shader 缓存一换驱动就作废。没有预热的轮次会跳过 draw，帧率虚高（2.4）。TOTK 日志每 2 s 的 `[vk] t=` 行里 `skipped` 必须是 0（`chain-exp3.sh` 统计）。LOR 日志里 `building=` 必须是 0（2.13、2.20）。
- **换驱动库会让 LOR 管线缓存失效。** exp42 和 exp55 不能交错跑，要分块，每块先预热。只改编译器 key 的构建（PD、FC）可以交错（2.20）。
- **锁 GPU 频率，并注意 CPU 调频。** 不锁频时，单轮帧率主要取决于 GPU 和 CPU 簇（policy4）的调频状态。LOR 分快、慢两种状态，A/B 要按状态分组（2.20）。`gpufreq_usage` 那一行不动，只说明 GPU 没下电，不是原因（2.20）。锁定用 `gpufreq_core` 的 979.2 MHz。`gpufreq_top` 的 sysfs 标称值不能直接当频率用（2.14）。
- **锁 DDR 频率。** `LOR_DDR=1 sh lorbench.sh …` 在这一轮里把 `ddr_devfreq` 的 `min_freq` 抬到最高档，结束后恢复。不锁时 DDR 在 4200–9600 MHz 之间跳，我们和原厂的每帧 GPU 时间都跟着变 13–16%，比大多数开关的效果大（2.26）。链脚本被 `kill -9` 时不会恢复，要手工写回 836000000。
- **计数器按每帧或每三角形归一。** 每帧 GPU_ACTIVE 和 ITER_FRAG_ACTIVE 的重复性在 2% 以内（2.14）。不同场景之间要先归一（2.12、2.17）。
- **后台 GPU 负载。** 平板空闲时 Wallpaper Engine（`io.wallpaperengine.weclient`）一直在用 GPU。计数器要覆盖整个采样窗口，并减去空闲基线。壁纸被遮住时停止，Settings 在前台空抓 GPU_ACTIVE 约 200 万（2.13）。LOR 全屏时不受影响（2.13）。
- **合成测试的限制。** `vulkan_tiles` 的 tiles.frag 适合做 pass 耗时对照，不能用来判断 shader 质量（2.16）。`tilescnt.sh` 每秒的片元线程只有满屏的约 3%，写回也可能被 CRC 跳过（2.16）。抓计数器要让负载覆盖整个窗口（2.13）。
- **LOR 的 Mesa 磁盘缓存只有 256M。** 应用自己设的上限，已经满了。一条链里交替三组以上编译开关会互相挤掉缓存，每一轮都在后台重编（`building>0`）。每帧 GPU_ACTIVE 不受影响，帧率和 CPU 侧的观察不可信。一条链最多两组设置，或者每组先预热到 `building=0`（2.27）。
- **无人值守时游戏可能起不来。** LOR 在启动时崩过一次，`lorbench` 的按键发到了前台的别的应用上。脚本现在连续 8 次查不到游戏进程就停（2.27）。新写的设备脚本只要发按键，都要先确认前台是目标应用。
- **单 shader 计时用斜率。** `vulkan_fsrun` 每次提交有 0.1–1 ms 的固定开销，用两个 pass 数之间的差算每个 pass 的时间；输入是合成的，带分支的 shader 在游戏内容下会更便宜（2.27）。
- **LOR 的纹理特化缓存。** 2.11 之前，文档中所有 LOR 测量里，大部分 draw 跑的都是通用 shader，纹理 info 没有特化。2.11 之后的数字要先确认 `building=0`（2.11）。
- **TOTK 的场景。** 2.2 和 2.4 对基准场景的描述不一致（见 0.5）。比较时要写清楚用的是哪个画面。
- **TOTK 显存。** 必须用 `tools/device/totkbench.sh`，它带显存看门狗（2.1）。
- **工具的坑。** toybox grep 不认 `\|`，过滤要用 `grep -E` 或分两条管道（2.20）。`.gitattributes` 让 `*.sh` 和 `*.py` 保持 LF。Windows 端不要用会把换行改成 CRLF 的编辑器保存设备脚本（6.3）。
- **设备连接。** 平板的无线调试端口断网后会变。用端口扫描（30000–49999）找（2.1）。2.20 时端口为 34275，2026-12-11 起为 34765，2026-12-13 平板重启后为 34779，`st-send.sh` 和 `tablet-st-scan.sh` 已改。
- **内存。** 2.14 的 CPU 采样时整机可用内存只有约 470 MB，swap 用了 5.3 GB。这种状态下的数字要注意。

## 2. 实验记录（2.1–2.68）

每节先给结论。旧实验的细节和原始数字见快照中同编号的章节，新增实验附有对应证据路径。

2.1–2.51 见 [EXPERIMENTS-2.01-2.51.md](EXPERIMENTS-2.01-2.51.md)，2.52–2.68 见 [EXPERIMENTS-2.52-2.68.md](EXPERIMENTS-2.52-2.68.md)，2.69 见 [EXPERIMENTS-2.69.md](EXPERIMENTS-2.69.md)。

## 3. 差距目前的结论

**TOTK 标题场景**：2.63 的 `ea91cc8`（当时默认 `IRD=27`）在 412.8 MHz、DDR 顶档下，每三角形 `GPU_ACTIVE` 约为原厂的 1.22 倍。2.64 在 DDR 2750、30 s 窗口下测得约 1.35 倍，写回计数器差距突出，`IRD=11` 是当前安全基线。游戏线程 CPU 约 25 ms/帧（2.63 §5）。两边都走 CPU copies，应用的搬运和 GPU 等待需要单独计时（2.65），tile 写回的候选见 2.66。

**已经排除（不是主因）**
- 片元 shader 静态编译质量：和原厂（主 shader 加 pilot）相比是 1.03 倍。数据在 `fixtures/lor-pipeline-stats-compare.txt`。静态比值的其他说法见 0.5。
- early-ZS 判定：没有 Force Late；LOR 的彩色 pass 本来就没有深度附件。
- render pass 固定开销：每帧多 0.4–2 ms。2.10 修了时间戳查询链，LOR 约 +13%，是其中一部分。
- 驱动 CPU 开销：每帧多约 0.5 ms。
- 屏障里 tiler 等 fragment：游戏内只占 5–10%。
- BO 内存标志、提交结束时的刷新方式（`PANVK_KBASE_MEM_SET/CLR`、`FLUSH_MODE`）：合成测试里在 4% 以内，看不出差别。
- 片元 shader 用 48 寄存器档位、开 AFBC CRC、降档、全部 r64：游戏里没有收益（2.14、2.16）。

**仍然存在**
1. **单个 pass 慢。** 早期数据显示，把 pass 串行跑来比，最差的是纯深度 pass（D32S8，2.4–2.8 倍）和带深度的 1920×1308 pass（2.4–3.3 倍）。2.17 按类拆开：1920×1280 类是指令发射打满，3408×2272 类是写侧 L2 停顿。数据：`fixtures/lor-pass-timing-serial.txt`。
2. **GPU 空闲。** 在途数为 1 时，GPU 要等 CPU 录完下一次提交。2.20 查明空档和 CPU 簇的调频有关（policy4 在最低档时 CPU 段变长）。ADPF 不锁频时 19.7 → 36.5 fps（2.20），见 0.6。
3. **片元每线程指令约 2 倍（CVT、SFU）。** 2.25 把它拆成两块：AO 的几个 shader 重复算 uniform 派生值（`PAN_G2_GCM_VN` 去掉大部分，剩 1.3 倍）；关掉 AO 以后场景和呈现部分仍是发射 2.18 倍、CVT 3.2 倍，这块还没动。

**2.29 的现状（锁 DDR，开关栈）**：整帧 1.29 倍，加 `BDA_PUSH=5` 是 1.20 倍。标题里原来的“3 倍”是没锁 DDR、没开这些开关时的帧率比。剩下的 4.15 M 周期：阴影 1.35–2.4（指令 2.7 倍）、AO 0.48、后处理 0.49（主要是纹理读）、其余 0.8–1.8。后处理的几个大 shader 单独跑已经持平（2.27），pilot 只占静态约 7%（2.27），transaction elimination 在游戏里目前是负收益（2.29）。外部纹理读偏多（游戏里 26.8 对 23.4 M，单 shader 测试里多 24–59%）还没查清（2.29）。

## 4. 下一步

1. **先定位 O3 拷贝和 flush 的关键路径（2.65）**。离线对照 `LARECOMP_VK_PROF`、`LARECOMP_LOG_GUEST_COPY`、`LARECOMP_LOG_BUFCOPY` 和现有日志，确认各自覆盖的调用点，为缺项准备计时。采样按帧分开记拷贝调用次数、实际字节数、CPU 搬运耗时、`renderer_flush()` 的 GPU 等待、游戏线程与渲染线程耗时、GPU 忙时和呈现间隔。能反复对应到同一调用点并解释帧间空档，才算找到候选；只见 `upload` 申请量或单轮 FPS 变化时，继续归因。
2. **复测时固定场景，再验证一致性和收益**。先在 O3 同机比较原厂和 PanVK `IRD=11`，固定游戏构建、存档、内渲和输出分辨率、帧率上限及 LSFG，记录 CPU 簇、GPU、DDR 档位与热状态。标题计数用 30 s 窗口，同时量真实游戏中的逐帧耗时。若关键路径确在应用，先考虑缩小同步范围或避免重复拷贝。若涉及驱动的映射或一致性，先用小缓冲验证原子访问、CPU→GPU 与 GPU→CPU 可见性及负载下的栅栏顺序。出现 `SIGBUS`、旧数据、渲染错误或 GPU fault 即保留 CPU copies。功能验证过关且同场交替 A/B 的关键路径耗时稳定下降，才有可计入 O3 的收益。8 Gen 3 同机原厂与 Turnip 对照要另行匹配同样条件。
3. **驱动基线已更新（2.67）**：默认 `IRD=59`、`EMPTY_CLEAR=2`，以下为 2.66 时的原文。驱动后续以 `IRD=11` 为基线。继续 chain167（`tools/work/lor-if104/chain167.sh exp146`），补齐 `IRD=59` 的回归、负载正确性和 TOTK、LOR 游戏 A/B，再决定是否改默认或换日常包。tile 写回先对原厂 RT 的格式、modifier、YTR，测 `PAN_G2_AFBC_YTR=1 / 3`。2.66 的交换链清屏候选属应用层，需要画面对照验证黑边，写回收益看 `BEATS_WR_TIB`、`L2_EXT_WRITE_BEATS` 和 GPU 时间。chain152 与 `AFBC_R32` 已测结果见 2.64、2.66。LSC、pre-pass / HSR、tiler 及 LOR 的 SFU 问题继续留档（2.63 §15、2.64）。

以下是 2.63 没有涉及的旧项目，保留（原文见括号里的节）：

- 投影 shader 每线程的指令数（2.45）：单独复现里原厂每线程 105 条、我们 164 条；按 2.45 的八类原因改编译器和 panvk。深度图那组排在后面。
- `PAN_G2_BDA_PUSH`：旧值和分支外读取已修（2.37）。剩每个 draw 重新拷贝；默认开不开等用户决定（0.5、0.6）。
- `CRC_BPP=8` 为什么读变多（2.29）：先离线看 CRC 无效时的 `force_clean_tile_write` 和预载模式。
- 纹理读偏多（2.46）：剩约 3.4 M 拍没有定位。
- TOTK 片元线程多 19%（0.746 对 0.626，2.62 ⑤）：对 discard draw 的 HSR / pixel kill / ZS update 标志。`sgtotk/c128/cap.tgz` 在平板上，没拉回。
- TOTK tiler 迭代器 0.074 对 0.047（2.62 ⑦）：还没拆过。
- 2.18、2.19 中没修的默认路径问题（0.5）；blend shader 的 sample ID（r29）是否要修。
- 之前列的 `pow`（`FPOW`）、8 ms 空档时间线（2.25、2.19）。

第 5 节（实验开关）移到 [KNOBS.md](KNOBS.md)，第 6 节（迁移到 Windows + adb）移到 [BUILD_AND_TEST.md](BUILD_AND_TEST.md)。

## 7. 文档地图

| 文件 | 内容 |
| --- | --- |
| 本文件 | 当前状态、速查、实验记录、下一步、迁移 |
| [BUILD_AND_TEST.md](BUILD_AND_TEST.md) | 构建，以及各个合成回归测试的参数 |
| [DATA_LAYOUT.md](DATA_LAYOUT.md) | 目录职责和发布规则 |
| [../device/README.md](../device/README.md) | 设备端脚本 |
| [../continuation.json](../continuation.json) | 机器可读的当前状态 |
| [archive/HANDOFF-2026-12-09.md](archive/HANDOFF-2026-12-09.md) | 2026-12-09 整理前的完整交接原文（逐字节保留，相对链接以 `tools/docs/` 为基准） |
| [archive/HANDOFF-2026-11-10.md](archive/HANDOFF-2026-11-10.md) | 10-30 到 11-10 的逐日实验记录（LOR 性能排查、test46 Eden 退出分析） |
| [archive/STATUS-2026-10.md](archive/STATUS-2026-10.md) | test10 时期的状态和更早的快照 |
