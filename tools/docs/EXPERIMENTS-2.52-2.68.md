# 实验记录 2.52–2.68（2026-12-11 至 12-13）

从 [HANDOFF.md](HANDOFF.md) 拆出，原文未改。章节号是稳定编号。

Policy marker: biblioklept

### 2.52 2026-12-11 平板回来：`sg100` 的结果（exp100，栈 i + guard 1，979.2 MHz，DDR 最高档）

平板没有重启过，状态干净；无线调试端口换成 34765。数据在 `work/lor-mcu99/sg100/`。

| 配置 | `GPU_ACTIVE` | `ITER_FRAG_ACTIVE` | 无迭代器 | `MCU_ACTIVE` | 帧率（SF） | 2 / 3 / 4 个 vsync 的帧 |
| --- | --- | --- | --- | --- | --- | --- |
| g1 第 1 轮 | 15.70 | 13.76 | 1.45 | 1.97 | 45.9 | 38 / 62 / 0 % |
| g1 第 2 轮 | 15.79 | 13.80 | 1.50 | 2.02 | 42.3 | 23 / 71 / 7 % |
| `IRD=27` 第 1 轮 | 14.97 | 13.41 | 1.00 | 2.17 | 43.7 | 29 / 66 / 4 % |
| `IRD=27` 第 2 轮 | 15.13 | 13.38 | 1.20 | 2.36 | 40.0 | 18 / 64 / 18 % |
| guard 4 第 1 轮 | 15.91 | 13.94 | 1.52 | 2.02 | 42.3 | 25 / 66 / 9 % |
| `ZS_GUARD_FPK=3` 第 1 轮 | 15.47 | 13.52 | 1.44 | 1.99 | 46.6 | 42 / 58 / 0 % |

（周期数单位 M / 帧。原厂 14.36。）

- **`IRD=27` 每帧少约 0.7 M 周期**（片元迭代器 −0.37，无迭代器时间 −0.3 到 −0.45），但帧率没有跟着涨，`MCU_ACTIVE` 多 0.2–0.35 M，片元中断时间多 10–20 倍。它在 TOTK 上慢 3%（2.11），所以只当作 `OWED_COMPUTE` 能拿到的上限，不是默认候选。
- **`ZS_GUARD_FPK=3` 少约 0.25 M**，只有一轮。**guard 4 没有收益**（tiler 少 0.55，片元多 0.18，总量持平）。
- **帧率随运行顺序下滑，不随开关变**：按时间顺序是 45.9、43.7、42.3、46.6、42.3、40.0 / 38.8 / 36.8、36.0（最后一个是没跑完的 guard 4 第 2 轮）。“两个帧率档”其实是 2 / 3 / 4 个 vsync 的帧的比例在变。GPU 频率是锁住的，每帧周期数没变，所以限制帧率的不是 GPU 每帧成本，更像 CPU 一侧或温度。这支持先做在途数重测，也说明游戏内对照要看每帧周期数，不能看帧率。

### 2.53 2026-12-11 在途数重测（exp104，LOR `u11_0_scrw`，栈 i + guard 1）

脚本 `work/lor-if104/chain-if104{,b,c,d}.sh`，数据 `work/lor-if104/sgif/` 和平板日志。只测了 1 和 2 两档（`-2` 对 LOR 等同于 1，见 0.6）。界面负载：采样窗口里拉 12 次通知栏（`device/uijank.sh`），读 SystemUI 的 `gfxinfo`。

**锁 979.2 MHz、DDR 最高档（两轮）**

| 配置 | 帧率 | `GPU_ACTIVE` / 帧 | 无迭代器 | `MCU_ACTIVE` | GPU 利用率 |
| --- | --- | --- | --- | --- | --- |
| 在途数 1（默认） | 36.3 / 35.8 | 15.81 / 15.99 M | 1.63 / 1.72 | 2.18 / 2.26 | 约 58% |
| 在途数 2 | 60.00 / 60.00 | 15.56 / 15.62 M | 1.27 / 1.26 | 1.80 / 1.81 | 约 95% |
| 在途数 2 + 组优先级低 | 59.99 / 59.99 | 15.65 / 15.62 M | 1.25 / 1.28 | 1.79 / 1.82 | 约 95% |

60 fps 是 LOR 自己的上限（原厂 59）。在途数 2 没有让每帧周期数变多，反而少 0.3 M（无迭代器时间和 MCU 各少约 0.4）。

**日常条件（不锁频）**

| 配置 | 不拉通知栏 | 拉通知栏时游戏帧率 | 界面帧中位 / 90 分位 | 界面掉帧 | 慢档轮次 |
| --- | --- | --- | --- | --- | --- |
| 不开游戏 | – | – | 5 / 7–8 ms | 0.4% | – |
| 原厂 | 58.9 | 51.2–53.6 | 10–11 / 27 ms | 0.8–1.3% | 10 轮里 1 轮（32 fps，20 / 46 ms，3.6%） |
| 在途数 1 | 26.6 / 31.1 | 27.5 / 28.0 | 5 / 6 ms | 0.7% | 2 轮里 0 |
| 在途数 2 | 51.2 / 51.5 / 60.0 | 45.3–49.6 | 14–15 / 36–38 ms | 1.2–1.4% | 10 轮里 2 轮（28–34 fps，34 / 46 ms，13%） |
| 在途数 2 + 组优先级低 | 60.0 | 45.5–49.5 | 14–15 / 36–38 ms | 1.3–1.4% | 8 轮里 3 轮（28–30 fps，34 / 46 ms，13%） |

- **帧率的决定因素是在途数，不是每帧 GPU 成本。** 在途数 1 时日常帧率只有 27–31：GPU 一直在等 CPU，调频器看到负载低，把 GPU 压在 570–650 MHz（2.20 的旧结论）。在途数 2 日常条件下跑到 51–60。
- **拉通知栏时比原厂差一档，但同一量级**：界面帧中位 14–15 ms 对 10–11 ms，游戏帧率 45–50 对 51–54。在途数 1 时界面完全不受影响（比原厂还顺），代价是游戏帧率减半。
- **慢档**：拉通知栏时偶发游戏和界面一起变慢，原厂也有（1/10），我们更重、更常见（5/18）。慢档里 DDR 平均频率更低、top 域标称值更高。原因没查。
- **调低组优先级没用**：慢档照样出现，其余数字不变。
- **TOTK**（标题场景，979.2 MHz，`skipped=0`）：在途数 1 是 29.56 / 28.43，在途数 2 是 29.99 / 28.70，不变差。

第一段有 4 次运行被 `lorbench` 新加的检查误拒：上一轮的 `pinfreq` 被 kill 后要等它的 `sleep 5` 返回才退出。已改成还原频率前先 `wait`（`75ecc82`）。改过的 `lorbench` / `lorstop` 三条路径（锁频被 `lorstop` 停、不锁频加钩子、原厂驱动被 TERM）上机演练过，还原点全部核对。exp104 默认配置 `regress` 36/36。

### 2.54 2026-12-11 在途数默认值改成 2（exp105）

exp105 只改了 `PANVK_KBASE_MAX_INFLIGHT` 的默认值（1 → 2），md5 `6470bf93…`。改回去：`setprop debug.mesa.panvk.kbase.max.inflight 1`。

**改之前核对的**（`work/lor-if104/gate-if2.sh`、`chain105.sh`）
- exp104 在在途数 1 和 2 下各跑一遍：`regress` 36/36，`vulkan_draw` 五种模式全过，`vulkan_owed` 的顺序用例（不开实验开关，S / L / E）全对，`dmesg` 0。
- LOR 结束帧截图（裁剪后）：在途数 1、在途数 2、栈 i + 在途数 2 三张画面一致，看过后已删。
- 10 分钟不锁频长跑（不设属性）：第 1 分钟 47.8 fps，之后稳定在 40.5–41.6；GPU 1497 MHz，最热的温区 85 °C 左右不再升，显存不涨，`dmesg` 0。

**不设任何属性时的数（这才是装上 exp105 实际得到的）**

| 配置 | 锁 979.2 MHz | `GPU_ACTIVE` / 帧 | 日常 | 日常 + 拉通知栏 |
| --- | --- | --- | --- | --- |
| exp105 默认（在途数 2） | 42.8 / 42.9 | 22.68 M | 42.4 / 45.7（GPU 1400–1560 MHz） | 26.0 / 26.1，界面中位 36 ms，掉帧 14–16% |
| exp105 + 在途数 1 | 29.6 / 31.2 | 22.9–23.0 M | – | – |
| exp105 + 栈 i + guard 1 | 60.0 / 60.0 | 15.59 M | 51–60（2.53） | 45–50，界面中位 14–15 ms（2.53） |

- **默认配置每帧 22.7 M 周期，栈 i + guard 是 15.6 M（少 31%）。** 在途数放开以后，这些默认关的开关直接决定帧率：默认配置 GPU 一直满载，43 fps；开了才到 60。
- **2.53 的“慢档”就是 GPU 满载**：默认配置下拉通知栏每次都是慢档（游戏 26 fps，界面掉帧 14–16%）。栈 i 在更高频率下有余量，所以只偶尔掉进去。
- 所以下一步是把栈 i + guard 的开关做成默认开（单独的提交，先过回归门），不然在途数 2 的好处只拿到一半，界面还更卡。

### 2.55 2026-12-11 栈 i + guard 默认开（exp106）

九个默认值改了（值就是一直在用的“栈 i + guard 1”）：`PAN_G2_GCM_VN=4`、`PAN_G2_UNIFORM_IF=8`、`PANVK_G2_ZS_PRELOAD=1`、`PAN_G2_FUSE_CSEL=1`、`PANVK_G2_TIB_SIZE=65536`、`PAN_G2_BDA_PUSH=5`、`PAN_G2_ISEL=255`、`PAN_G2_IDVS_SPEC=1`、`PANVK_G2_ZS_GUARD=1`。每个都能用对应的属性设 0 关掉。exp106 md5 `ecb61961…`，等于这次提交的驱动树。这也是 Claude 自己定的（原来记在 0.6 等用户决定）。

**依据**（`work/lor-if104/chain106.sh`，exp106 对 exp105，全程不设属性）
- `regress` 36/36，`vulkan_draw` 五种模式全过；tiles 夹具图 16 组 md5 和 exp105 相同；`dmesg` 0。
- LOR 锁 979.2 MHz：59.97 / 60.00 fps，每帧 15.65 / 15.61 M 周期（exp105 默认是 42.8 fps、22.68 M）。结束帧截图正常。
- LOR 日常：51.5 / 60.0 fps；拉通知栏时 32.5 / 33.9 fps，两轮都在慢档（界面中位 36 ms，掉帧 13%）。
- TOTK 标题场景（979.2 MHz）：exp105 28.32 / 28.56，exp106 28.39 / 27.91 / 28.28，`skipped=0`，截图一致。两边都在游戏自己约 30 fps 的上限上，帧率看不出差别；按三角形数归一的 `GPU_ACTIVE` exp106 多 4.5–5.9%（14.93 / 14.75 → 15.61 / 15.62），**哪个开关在 TOTK 上变贵没查**。

**没解决的**
- **拉通知栏时的慢档**（`work/lor-if104/chain-slow.sh` + `uihook.sh`，每秒采 GPU 当前 / 最高频率、DDR、CPU 各簇、最热温区）：
  - 次数：exp106 不设属性 5 轮里 4 轮慢，同时交替跑的原厂 5 轮全部正常。累计在途数 2 下 35 轮里 18 轮，原厂 15 轮里 1 轮。
  - **慢档和系统给的 GPU 最高频率一起出现**：慢的轮次 `gpufreq_core/max_freq` 平均 1140–1230 MHz、DDR 平均 6.2–6.7 GHz；正常的轮次最高频率 1275–1320 MHz、DDR 8.0–8.2 GHz。最热温区在慢的轮次反而低（64–66 对 73–77 °C），所以不是简单的过热降频。谁在压最高频率没查。
  - 原厂这时 GPU 固定在约 965 MHz、DDR 一直是 9600，游戏 51–54 fps。我们同样的事要 1100 MHz 以上。
  - **DDR 锁在最高档**（`LOR_DDR=1`）后慢档变轻：5 轮里 4 轮是游戏 35–41 fps、界面中位 25 ms、掉帧 3%（和原厂那一轮慢档相当），1 轮完全正常（52 fps，界面 13 / 28 ms）。
  - `PANVK_G2_ADPF=60` + `ADPF_THREADS=6` 没用（5 轮里 3 轮慢）。组优先级没用（2.53）。
  - 仓库里没有原厂怎么让 DDR 升档的记录（只读子代理查过）：`vsnap_trace` 只钩了 `ioctl` / `mmap`，原厂发而我们没发的 ioctl 有 nr 6、13、17、24、54、63，含义没解。要定位得在平板上对原厂驱动下的游戏进程抓 `openat` / `ioctl` / binder，并对比 `ddr_devfreq` 的投票节点。
  - **原因在 2.56 查清并解决**：系统的逐帧调频没有接管我们的驱动。
- **不锁频时有两种状态**：GPU 1392 MHz / 60 fps 和 GPU 1593 MHz / 51 fps。在途数 2 下队列里一直有提交，调频器看到的“忙”不代表迭代器真的满载。原因见 2.56（系统没接管时由普通调频器管）。
- 每帧成本还比原厂多 8.6%（15.6 对 14.36 M）。锁 979 MHz 时利用率约 95%，原厂约 86%。

### 2.56 2026-12-11 系统的逐帧调频没有接管我们的驱动：内核要求 fence 带一个私有标志（`PANVK_KBASE_FRAME_FENCE`）

**现象**（`work/lor-if104/` 的 `chain-diag.sh`、`chain-long.sh`、`chain-hotcold.sh`，LOR `u11_0_scrw`，不锁频）
- 原厂驱动下游戏一启动，`gpufreq_core/dynamic/user_freq` 就被写成 854–979 MHz，`gpufreq_top` 跟着核心频率走，DDR 投票通道 3 的下限在 4200–9600 之间逐帧变，SoC 温度 67–70 °C，59.0 fps。
- 我们的驱动下 `user_freq` 一直是 0，`gpufreq_top` 停在 238 MHz，DDR 自己浮动。GPU 被普通调频器顶到 1392 MHz（60 fps）或 1593 MHz（51 fps，2.55 里“两种状态”的那一种），SoC 80–83 °C。冷启动、热启动都一样（`chain-hotcold.sh`），所以和启动时的系统状态无关。

**是谁在调**（`perfprobe.sh`、`chain-log.sh`、`chain-tr.sh`）
- `vendor.xring.hardware.schedgenius.service`（logcat 标签 `SchedGenius`）握着 `user_freq`、`gpufreq_top/userspace/set_freq`、`l3_devfreq/min_freq`、`/dev/ddr_vote_dev`。原厂驱动下它打印 `schedGovernor: pid …, addLayer … regulator resume`，之后一个线程每秒投票约 75 次。我们的驱动下只有 `gpu collection add layerId`，过约 30 秒 `layer … destroyed`，从不 `addLayer`。
- 小米的 `com.xiaomi.joyose` 每 10 秒给游戏开或关 `SpMode:AnonymousMode2`。这个模式和接管无关：原厂在模式为 0 时就被接管，我们在模式为 1 时也没被接管。
- 每帧的账由 `libgui` 通过 `/dev/xr_fbt`（内核模块 `perf_actuator`）记：`queueBuffer` 的 ioctl 带着这一帧的 fence fd，内核用进程号和 sync file 地址做键登记（`insert_fence_addr`）。两个驱动下这些 ioctl 一样。

**差在哪**（把平板的 `mali_kbase.ko` 拉回来反汇编，`work/lor-if104/ko/`）
- 这个内核的 `struct base_fence` 是 12 字节：上游的 `fd`、`stream_fd` 之后多一个字节标志。`kbasep_kcpu_fence_signal_init` 把它存进命令（`info + 0x29`），`kbasep_kcpu_fence_signal_process` 在 `dma_fence_signal` 之后检查它，为 1 才调用 `on_gpu_fence_signal(tgid, tid, sync_file, seqno)`。`tid` 是最近一次往这个 KCPU 队列入队的线程。
- 原厂驱动每帧入队一组 `CQS_WAIT`、`FENCE_SIGNAL`（带标志）、`CQS_SET`，4 秒里回调 261 次、每次都配上登记（`fetch_fence_id` 返回 1）。
- 我们每个带信号量的提交都建一个 fence（LOR 每帧 2 个），标志是 0，回调 0 次。`perf_actuator` 里登记的条目没人取走，同一地址再来时就不再登记（4 秒里 226 次只登记了 41 次）。`kbase_kmod.c` 里的 `struct base_fence` 早就有 `fence_signal` 这个字段，一直填的是 0。

**改法**：`PANVK_KBASE_FRAME_FENCE`
- `1`：`panvk_QueueSignalReleaseImageANDROID` 在公共代码消费信号量之前，找出这些信号量挂在哪次 CSF 提交上（`pan_kmod_kbase_sync_frame_fence_fd`），另建一个带标志的 fence 等同一次提交，把它交给合成器。每帧一个，和原厂一样。它和被换掉的 fence 等的是同一个条件，所以上屏时机不变。信号量都已完成、不是 CSF 提交、或跨了两个组时不建，沿用原来的 fd。
- `2`：每个提交 fence 都带标志（第一版试验，exp107）。系统也接管，但没上屏的那个 fence 回调时配不上登记，`perf_actuator` 会把它当“先完成后登记”的条目插进表里（4 秒 194 条），留下脏条目。只留作对照。
- `0`：不带。

**结果**（LOR `u11_0_scrw`，不锁频，日常条件）
- 内核追踪（`chain-tr.sh` + `trhook.sh` 的 kprobe，4 秒窗口）：exp108 标志 1 时回调 261 次、`fetch_fence_id` 返回 1 共 260 次、`queueBuffer` 登记 260 / 260，没有脏条目。和原厂的计数一样。
- 190 秒长跑（`chain-ff.sh` → `chain-long.sh`）：

  | 配置 | fps | `user_freq` | GPU 核心 / 顶层 | SoC 温度 |
  |---|---|---|---|---|
  | exp106，不带标志，冷启动 | 58.50 | 0 | 先 1593 后 1392 / 238 MHz | 72–82 °C |
  | exp106，不带标志，热启动 | 60.00 | 0 | 1392 / 238 MHz | 75–84 °C |
  | exp108，标志 1 | 59.44 | 979 | 979 / 979 MHz | 68–78 °C |
  | exp107，标志 2 | 58.17 | 979 | 979 / 979 MHz | 68–73 °C |
  | 原厂 | 59.03 | 854–979 | 876–979 / 同核心 | 67–71 °C |

  logcat 里带标志后出现 `schedGovernor: pid …, addLayer … regulator resume`，和原厂一样。
- 拉通知栏（`chain-slow.sh`，每轮 30 秒，界面是 SystemUI 的帧统计）：

  | 配置 | 轮数 | 游戏 fps | 界面中位 / 90 分位 | 掉帧 |
  |---|---|---|---|---|
  | exp108 标志 1 | 6 | 50.1–53.3 | 10–11 / 27 ms | 1.0–1.2% |
  | 原厂（和上一行交替） | 6 | 51.3–53.2 | 10–11 / 27 ms | 1.1–1.3% |
  | exp109 标志 1 | 5 | 50.3–52.7 | 11 / 27 ms | 1.1–1.2% |
  | exp109 标志 0（和上一行交替，同一个驱动） | 5 | 49.0、46.0、45.9、28.2、28.2 | 13 / 36–38 ms；慢的两轮 32–34 / 46 ms | 1.4%；慢的两轮 12.3–12.7% |

  带标志的 11 轮没有一轮进慢档，GPU 全程 979 MHz、DDR 9600。2.55 里没解决的“拉通知栏时的慢档”和“不锁频时的两种状态”都是系统没接管造成的。
- 带标志跑完的结束帧截图正常；每条链跑完 `dmesg` 0，属性清空，游戏库还原。
- exp109 比 exp108 多一个条件（审查提出）：上屏等的信号量里只要有一个不是挂在同一个组的 CSF 提交上（导入的 sync file、别的组、还没提交、不是 drm syncobj），就不建新 fence，沿用公共代码给的那个。否则新 fence 会比被丢下的那个等待先完成，合成器可能提前取帧。

**接管之后的限制**：系统把 GPU 定在 979 MHz（原厂 854–979）。我们每帧 15.6 M 周期，在 979 MHz 上约占 96%，原厂约 86%。所以接管以后帧率能不能稳在 60，取决于每帧成本还差的 8.6%；比这个存档更重的场景会先掉帧。

**TOTK**（`chain-totk-ff.sh`，exp109，标题场景，不锁频，每个驱动先预热一轮）
- 系统不对 TOTK 做逐帧调频：原厂驱动下 `user_freq` 也是 0，`gpufreq_top` 238 MHz。所以标志对它没有作用，也没有副作用：标志 0 是 14.51 / 14.66 fps，标志 1 是 14.55 / 14.59 fps，`skipped` 1–2，`dmesg` 0。
- **新发现的差距**：同样不锁频，原厂 22.0–22.2 fps，我们 14.5–14.7 fps。普通调频器看到约 70% 的占用，把 GPU 留在 330–470 MHz。按三角形归一，我们的 `GPU_ACTIVE` 是原厂的 2.1 倍（20.0–20.7 对 9.3–9.5），`GPU_ITER_ACTIVE` 约 1.9 倍，`MCU_ACTIVE` 92 对 54–58 M/s。以前 TOTK 只在锁 979 MHz 下比过（两边都顶在游戏约 30 fps 的上限上），所以一直没看到。**这里的周期比值是初步的，同频率的复核见 2.57（412.8 MHz 下 1.59 倍）**：两边的工作点不一样（我们 405–467 MHz、DDR 到过 7.5–9.6 GHz；原厂 329–378 MHz、DDR 不超过 5.4 GHz），而每帧周期随这两样变；我们每一轮 `skipped` 都不是 0（1–8），不符合预热规则。下一步先在同一个锁定频率、DDR 锁定下抓两边的计数器。

- 按日志帧率换算成每帧（`sgtotk/ff-*-cnt.json`，我们四轮平均对原厂两轮平均，单位千）：

  | 计数器 | 我们 | 原厂 | 比值 |
  |---|---|---|---|
  | `FRAG_QUADS_RAST` | 23 831 | 23 467 | 1.02（像素量相同） |
  | `GPU_ACTIVE` | 18 444 | 10 248 | 1.80 |
  | `ITER_FRAG_ACTIVE` | 10 641 | 6 422 | 1.66 |
  | `ITER_TILER_ACTIVE` | 2 076 | 1 384 | 1.50 |
  | `MCU_ACTIVE` | 6 362 | 2 541 | 2.50 |
  | `EXEC_ISSUE_SLOT_ANY` | 182 869 | 112 953 | 1.62 |
  | `EXEC_INSTR_CVT` | 30 555 | 12 807 | 2.39 |
  | `EXEC_STARVE_ICACHE` | 12 959 | 6 024 | 2.15 |
  | `ATTR_ISSUE` | 12 262 | 1 328 | 9.24 |
  | `LS_MEM_READ_SHORT` | 12 258 | 1 983 | 6.18 |
  | `BEATS_RD_LSC` / `BEATS_WR_LSC` | 4 026 / 4 206 | 1 316 / 1 163 | 3.06 / 3.62 |
  | `BEATS_WR_TIB` | 8 517 | 5 197 | 1.64 |
  | `CSHWIF0_WAIT_BLOCKED` | 10 923 | 412 | 26.5 |
  | `FRAG_PRIM_RAST` | 79 | 166 | 0.47（原厂另有 `FRAG_PRIMITIVES_OUT_PRE_PASS` 62.5，我们是 0） |
  | `FRAG_TRANS_ELIM` | 0 | 19 | — |

  初步的起点（同样受上面工作点不同的限制）：属性单元消息多 9 倍、load/store 读多 6 倍、CVT 多 2.4 倍，都在片元侧；`CSHWIF0_WAIT_BLOCKED` 和 `MCU_ACTIVE` 是命令流里的等待。这些开关此前都是按 LOR 的 shader 调的，TOTK 的 shader 没有离线对过。注意这组数是在 330–470 MHz 下采的，锁 979 MHz 下原厂的每帧周期还没有。

**决定：默认值改成 1**（exp110，我自己定的）。依据是上面同一驱动的通知栏对照、190 秒长跑、内核追踪，以及 TOTK 上没有变化。改回去：`setprop debug.mesa.panvk.kbase.frame.fence 0`。

exp110（md5 `09d5a962…`，不设任何属性，`chain110.sh`）：
- `regress` 36/36；`dmesg` 0；LOR 结束帧和 TOTK 标题画面截图正常。
- LOR 拉通知栏 3 轮：52.8 / 51.1 / 50.3 fps，界面 10 / 27 ms，掉帧 1.1–1.3%。
- LOR 日常 190 秒：**55.49 fps**（exp108 那次是 59.44）。这一轮紧跟在 `regress` 后面、SoC 80 °C 起跑，所以又补了一组冷却后交替的（`chain-daily.sh`，exp110，默认对属性关掉标志，中间不跑合成负载）：

  | 轮次 | 配置 | fps | GPU | DDR 平均 | SoC |
  |---|---|---|---|---|---|
  | d1（34 °C 起跑） | 默认（接管） | 54.22 | 979 MHz | 7.84 GHz | 58–64 °C |
  | z1 | 标志 0 | 59.99 | 1392 MHz | 8.32 GHz | 73–83 °C |
  | d2 | 默认（接管） | 58.18 | 979 MHz | 8.85 GHz | 68–79 °C |
  | z2 | 标志 0 | 51.69 | 1593 MHz | 7.78 GHz | 79–87 °C |

  接管的四次长跑（含 exp108、`chain110`）帧率跟着 DDR 平均档位走：7.84 → 54.2，8.38 → 55.5，8.85 → 58.2，9.07 → 59.4 fps。热启动不是原因（最冷的一轮最慢）。`user_freq` 四次都是 979 MHz，系统在调的是 DDR；我们在 979 MHz 上没有余量，DDR 一低就掉帧，原厂有 14% 的余量所以稳在 59。不接管的十次长跑是两种状态：六次 58.5–60，四次 51–52。**两边平均都在 56–57 fps，默认开换来的是通知栏不掉慢档和低 5–15 °C，不是日常帧率。**
- TOTK 标题场景 15.08 fps（`skipped` 8，没预热），和不带标志时一样。

**同一天的其他结果**（都在 exp106 上，接管机制查清之前做的）
- 合成闸门（`lor-mcu102/chain-g102.sh`、`lor-g104/gate104.sh`，`TAG=exp106`）：`vulkan_owed` 的两个反例照常报错，off / w1 / w3 / w3i 的 `bad_iterations=0`；`regress` 在默认、`OWED_COMPUTE=3`、`ISEL` 767 / 33535 / 98303、`PASS_NOSIG=7` 下都是 36/36；`vulkan_draw` 五种模式全过；48 张夹具图 err=0；`dmesg` 0。
- 游戏内开关（`lor-g104/chain104.sh`，锁 979.2 MHz、DDR 最高档，全部 60 fps，两轮每帧 M 周期）：

  | 配置 | 第一轮 | 第二轮 | 结论 |
  |---|---|---|---|
  | 默认 | 15.58 | 15.68 | 基线，两轮差 0.1 |
  | `PANVK_G2_ZS_GUARD_FPK=3` | 15.49 | 15.44 | 约 −1%，两轮都低；进默认前还差 TOTK 的周期数 |
  | `PAN_G2_ISEL=767` | 15.60 | 15.54 | 没有差别 |
  | `PANVK_G2_PASS_NOSIG=7` | 15.58 | 15.62 | 没有差别 |
  | `PANVK_G2_OWED_COMPUTE=1` | 15.78 | 15.80 | 变差（MCU 2.3–2.4 对 1.8） |
  | `PANVK_G2_OWED_COMPUTE=3` | 15.65 | 15.85 | 变差 |

- 负载受内存限制（`lor-if104/util.py`）：锁 979 MHz、DDR 最高档时每帧 15.6 M 周期，`GPU_ACTIVE` 约 940 M/s（96%）；不锁频跑到 1392–1466 MHz、DDR 浮动时每帧约 21 M 周期。频率高了 45%，每帧的 GPU 时间只从 15.9 ms 降到约 15.1 ms。所以提 GPU 频率换不来多少帧率，DDR 和 L3 的档位更要紧，这也是系统接管后（DDR 被投在高档）979 MHz 就够的原因。
- TOTK 多出来的 GPU 时间（`lor-if104/chain-totk.sh`，exp106，锁频，标题场景；两轮之间噪声有 8%）：按百万三角形归一的 `GPU_ACTIVE`，默认 52.1 / 48.3，关三个 panvk 开关 49.5 / 47.6，关六个编译器开关 47.0 / 45.6。编译器那组让 shader 工作量下降（`COMPUTE_ACTIVE` 44.6 → 40.6），但没有迭代器在跑的时间变多（13.2–13.7 → 15.6–17.2）。标题场景在游戏自己约 30 fps 的上限上，GPU 只忙 42%，帧率不受影响。是六个里的哪一个没有定位。
- 原厂发而我们不发的 kbase ioctl 都认出来了：nr 6 `MEM_QUERY`、13 `GET_DDK_VERSION`、17 `GET_CONTEXT_ID`、24 `STREAM_CREATE`（时间线流）、54 `CONTEXT_PRIORITY_CHECK`、63 是 128 字节的建组（我们用 nr 58 的 112 字节版本，优先级同为 1）。没有一个带性能提示。游戏进程打开的设备节点和性能库两边相同。

### 2.57 2026-12-11 TOTK 同频率对原厂：每帧 GPU 周期 1.5–1.6 倍是真的；CPU 不是瓶颈（2026-12-12 更正，见 2.63）；热点 shader

脚本和数据在 `work/lor-if104/`（`chain-totk-pin.sh`、`chain-totk-cpu.sh`、`chain-totk-prof.sh`、`totkhot.py`、`sgtotk/`）。exp110，默认配置，标题场景，DDR 锁最高档（CPU 采样和热点采样两轮没锁）。

**同一锁定频率下的差距**（`totkab.sh`，每个驱动先预热一轮，交替两轮，t ≥ 50 s；每帧，千）

| | 979.2 MHz 我们 | 原厂 | 比值 | 412.8 MHz 我们 | 原厂 | 比值 |
|---|---:|---:|---:|---:|---:|---:|
| 帧率 | 28.39 / 27.82 | 28.99 / 29.13 | | 21.76 / 21.58 | 27.71 / 27.73 | |
| `skipped` | 1 / 0 | 0 / 43 | | 0 / 0 | 1 / 1 | |
| `TRIANGLES` | 298 / 312 | 330 / 326 | 0.93 | 350 / 355 | 351 / 357 | 1.00 |
| `GPU_ACTIVE` | 14 756 / 15 543 | 10 019 / 10 005 | 1.51 | 14 024 / 14 254 | 8 798 / 8 953 | 1.59 |
| `ITER_FRAG_ACTIVE` | 7 973 / 8 344 | 5 132 / 5 113 | 1.59 | 7 936 / 8 040 | 5 350 / 5 450 | 1.48 |
| `ITER_TILER_ACTIVE` | 1 756 / 1 834 | 1 251 / 1 232 | 1.45 | 1 689 / 1 714 | 1 179 / 1 201 | 1.43 |
| 无迭代器（`GPU_ACTIVE − GPU_ITER_ACTIVE`） | 4 717 / 5 036 | 3 297 / 3 317 | 1.47 | 3 945 / 4 044 | 1 919 / 1 951 | 2.06 |
| `MCU_ACTIVE` | 5 611 / 5 971 | 3 741 / 3 763 | 1.54 | 4 921 / 5 033 | 2 379 / 2 417 | 2.08 |

- 979 MHz 两边都顶在游戏约 30 fps 的上限上，帧率看不出差别；412.8 MHz 是 GPU 受限的（21.7 对 27.7 fps），**以后 TOTK 的对照都在 412.8 MHz、DDR 锁定下做**。
- 412.8 MHz 每帧多 5.26 M 周期：片元迭代器 +2.59 M，无迭代器时段 +2.06 M，tiler +0.51 M，compute −0.25 M（原厂用 compute 跑 pilot）。
- 其余计数器（412.8 MHz，我们 / 原厂，千）：`EXEC_ISSUE_SLOT_0 + _1` 290 250 / 184 496（1.57）；`EXEC_INSTR_CVT` 31 868 / 13 841（2.30）；`EXEC_INSTR_FMA` 35 295 / 28 826；`EXEC_INSTR_NARROW` 316 / 2 744；`ATTR_ISSUE` 13 485 / 1 270；`LS_MEM_READ_SHORT` 13 578 / 1 948；`LS_MEM_READ_FULL` 1 322 / 80；`LS_MEM_WRITE_FULL` 1 435 / 250；`BEATS_WR_TIB` 8 883 / 5 648（1.57）；`L2_EXT_WRITE_BEATS` 5 132 / 2 867（1.79）；`FRAG_QUADS_RAST` 23 951 / 25 388；`FRAG_SHADER_THREADS` 17 873 / 15 883（1.13）；`CSHWIF0_WAIT_BLOCKED` 8 166 / 281。原厂有 `FRAG_WARPS_PRE_PASS` 142、`FRAG_QUADS_HSR_BUF_*`，四个 CSHWIF 各自 enabled 约 6.6–7.2 M，我们是 8.5 / 1.2 / 1.9 / 0 M。
  - 我们用少 6% 的 quad 着色了多 13% 的线程：原厂在 early-ZS 之后还丢掉约 18% 的 quad（FPK 或 HSR），我们约 1.5%。
  - 属性消息和短读几乎一比一，是 `LD_PKA`（动态 UBO 的 `load_ubo`，常量下标加常量偏移）。按条数只占发射指令的约 4.6%（原厂 0.7%）。

**CPU 不是瓶颈**（2026-12-12 更正，见 2.63：这一条只说明驱动线程和 SDL 线程没有跑满；游戏线程 `Thread-9` 每帧约 25 ms CPU 仍在帧时间的关键路径上，2.63 §5）（`chain-totk-cpu.sh`，不锁频，`/proc/<pid>/task/*/schedstat` 30 秒差值，各两轮）：游戏线程（`Thread-N`）两边都占 1.35–1.5 个核（我们 89–94 ms/帧，原厂 65–66 ms/帧，随时间而不是随帧数走）；`SDLThread` 我们 7.3–8.2 ms/帧，原厂 2.2–2.3 ms/帧；原厂另有 `mali-event-hand` 1.9 ms/帧。帧率 15.05 / 14.52 对 22.87 / 22.39，GPU 378–390 MHz、占用 71–72，原厂 296–335 MHz、占用 63–65。不锁频时帧率由每帧 GPU 周期决定（调频器按占用率把频率留在低档）。脚本里的 `window_ms` 不可用（toybox `date` 没有 `%N`），按 30.3 秒算。

**热点 shader**（`chain-totk-prof.sh`：`PANVK_G2_FS_PROFILE=5`、`PANVK_G2_DUMP_BIN=1`，14.63 fps，`skipped=1`；`totkhot.py` 按“样本数 × 静态指令数”排，不计循环和分支）

| 哈希 | 字节 | 样本 / 帧 | 指令 | 寄存器 | FAU 字 | 权重 | 最多的指令 |
|---|---:|---:|---:|---:|---:|---:|---|
| `3a73c962` | 5376 | 2 147 829 | 672 | 32 | 54 | 19.8% | FADD 115、FMUL 88、BRANCH 77、FMA 68、TEX_SINGLE 63、MOV_IMM 52、FCMP 49 |
| `7d5010c1` | 3584 | 2 147 829 | 448 | 64 | 20 | 13.2% | FMA 145、FMUL 111、FADD 40、MOV 28 |
| `7a11f887` | 3456 | 2 147 829 | 432 | 64 | 34 | 12.7% | FMUL 93、FMA 47、MOV 38、U32_TO_F32 28、FADD_IMM 28、F32_TO_U32 26 |
| `06684f3b` | 4096 | 1 484 919 | 512 | 48 | 50 | 10.4% | FMUL 121、FMA 109、MOV_IMM 42、LD_PKA 27 |
| `08eaafce` | 9088 | 371 230 | 1136 | 64 | 126 | 5.8% | FMA 213、FMUL 194、MOV 114、LD_PKA 82、LOAD 33 |
| `9160acde` | 1280 | 2 147 829 | 160 | 32 | 12 | 4.7% | FMAX 26、FADD 21、FMIN 20 |

- 前五个占有片元 shader 的 draw 的静态权重约 62%，都是每帧一次的全屏 pass（2 147 829 个样本是一整屏）。槽 `00000000`（每帧 41 个 draw、62 万顶点、351 万样本）是没有片元 shader 的 draw（`g2_fsprof_slot` 里 `fs == NULL`），不算在内；带应用自己遮挡查询的 draw 不采集。
- 按权重的指令构成：FMUL 18.0%、FMA 16.6%、FADD 8.5%、MOV 7.0%、BRANCH 4.6%、没解出来的 4.4%、MOV_IMM 4.0%、TEX_SINGLE 3.0%、`LD_PKA` 2.9%。
- 手上的 TOTK NIR dump（`work/totknir/`）只有 14000 字节以上的 7 个，都不是热点。它们里 `load_ubo` 80–516 条，常量下标加常量偏移的占 50–255 条，全部来自动态 UBO（表 0）；`fs-5` 有 1057 次溢出。
- **UBO 搬进 FAU 先不做**：条数占比小（上面的 4.6%），最热的三个 shader 几乎没有 `LD_PKA`，`08eaafce` 的 FAU 已经用到 126 字；拷贝在顶点 / tiler 队列上做，`g2_bda_push_widen_dst` 的加宽会让那个队列在 TOTK 每帧约 200 个全局屏障上等片元，正好是已经占差距四成的无迭代器时段。要做的话先用 `tiles_ubo` 合成用例量出每条属性消息的周期数。
- `g2_bda_push_widen_dst` 只看全局开关 `PAN_G2_BDA_PUSH`，不看命令缓冲里有没有带预载字的 shader。TOTK 没有这样的 shader，加宽却照样生效。

### 2.58 2026-12-11 TOTK：`PAN_G2_BDA_PUSH` 的屏障加宽白等，改成只在建过 device address buffer 的设备上加宽（−6% 周期）；HSR 复测；热点 shader 单独对原厂

脚本 `work/lor-if104/chain-totk-sw.sh`，数据 `sgtotk/{s1d,s2d,s3d,swd,s1b,s2b,swb,s1f,s2f}-cnt.json`。exp110，412.8 MHz，DDR 锁最高档，只改属性；改了编译缓存键的开关先预热一轮。每帧，千。

| | 默认（4 轮） | `PAN_G2_BDA_PUSH=0`（3 轮） | `PANVK_G2_ZS_GUARD_FPK=3`（2 轮） |
|---|---:|---:|---:|
| 帧率 | 21.94 / 22.05 / 21.72 / 21.63 | 24.97 / 22.88 / 21.89 | 21.96 / 22.14 |
| `skipped` | 0 | 0 / 0 / 4 | 0 |
| `GPU_ACTIVE` | 13 491 / 13 580 / 14 098 / 13 839 | 12 771 / 12 247 / 12 731 | 14 004 / 13 066 |
| 无迭代器 | 3 830 / 3 834 / 3 950 / 3 947 | 3 452 / 3 027 / 3 102 | |
| `CSHWIF0_WAIT_BLOCKED` | 7 782 – 8 170 | 5 908 / 5 747 / 5 982 | |
| `MCU_ACTIVE` | 4 766 – 4 926 | 4 708 / 4 264 / 4 396 | |
| `ITER_FRAG_ACTIVE` | 7 613 – 7 992 | 7 322 / 7 235 / 7 558 | |
| 每千三角形 `GPU_ACTIVE` | 40.86 / 41.46 / 40.20 / 39.91 | 38.35 / 36.46 / 35.80 | |
| 线程 / quad | 0.744 – 0.746 | | 0.746 / 0.745 |

- **`PAN_G2_BDA_PUSH=0` 每帧少约 8.5% 周期**（无迭代器 −0.7 到 −0.8 M，`CSHWIF0_WAIT_BLOCKED` −2 M）。TOTK 没有一个 shader 带预载字（导出的 247 个模块里没有 `PhysicalStorageBufferAddresses`），这部分全是 `g2_bda_push_widen_dst` 的加宽：TOTK 每帧约 200 个只挡片元的屏障，加宽以后顶点 / tiler 队列也跟着等。帧率的变化比周期小（2–4%），因为帧时间里还有一段串行的 CPU。24.97 那一轮是带诊断的预热轮，周期数和另两轮一样，只是空闲少，原因没查。
- **`ZS_GUARD_FPK=3` 对 TOTK 没有影响**（线程 / quad 不变，周期在默认的范围里）。2.55 欠的 TOTK 检查补上了。
- 预热轮顺带导出了 157 个 TOTK 片元 shader 的 NIR（`sgtotk/nir/`）。主机重放出来的大小和平板上的二进制对不上（`replay_nir` 的输入和驱动里不完全一样），所以改成在驱动里直接导 SPIR-V 并记下对应的二进制哈希，见下。

**exp111（按特性位判断，对 TOTK 无效）。** `g2_bda_push_widen_dst` 先看设备：没有开 `bufferDeviceAddress` 特性、也没有加载过带预载字的 shader（`dev->g2_promo_seen`，`panvk_shader_upload` 里置位）就不加宽；`PANVK_G2_BDA_WIDEN_ALWAYS=1`（`debug.mesa.panvk.g2.bda.widen.always`）恢复成总是加宽。`chain111.sh`（数据 `sgtotk/{xw,x1,a1,x2,a2}-cnt.json`、`sg111/`）：

- 回归 36/36；`vulkan_bdawrite` 四个用例 200 帧全对，但 trace 文件没建出来，没拿到 `promoted=` 的计数，而且这个用例自己开了特性位，测不到新逻辑。
- TOTK（412.8 MHz）默认两轮 `GPU_ACTIVE` 13 713 / 13 511、`CSHWIF0_WAIT_BLOCKED` 7 962 / 7 806，总是加宽两轮 13 507 / 13 909、7 795 / 8 081：**没有差别**。TOTK 的 247 个模块里没有 `PhysicalStorageBufferAddresses`，但它开了特性位（开了不用），所以门控恒为真。
- LOR（979.2 MHz、DDR 锁定、带计数器）默认 59.99 / 59.99 fps、`GPU_ACTIVE` 15 814 / 15 738；总是加宽 57.57 / 59.98、16 431 / 15 731。两臂在 LOR 上走同一条路径，57.57 那轮（`CSHWIF0_WAIT_BLOCKED` 10 883，其余 61–78）是离群值。

**exp112 / exp113：改成看有没有建过带 `SHADER_DEVICE_ADDRESS` 用途的 buffer**（`dev->g2_bda_buffer_seen`，`panvk_CreateBuffer` 里置位；`g2_promo_seen` 留着兜底）。预载字读的地址只能来自这种 buffer，而 buffer 一定先于对它的写入和屏障建出来，所以这个条件没有“屏障录完才出现第一个 promo shader”的窗口。两个标志第一次置位时各打一行日志（`panvk g2: first ...`）。exp113 = exp112 加下面的 `PANVK_G2_HSR_PASS`，默认行为相同。`chain113.sh`（exp113，md5 `232752a9cfca7ae97c7378fc6907ee3e`；数据 `sgtotk/{xw,x1,a1,x2,a2,x3}-cnt.json`、`sg113/`）：

| TOTK 412.8 MHz，每帧，千 | 默认 x1 / x2 / x3 | 总是加宽 a1 / a2 |
|---|---:|---:|
| 帧率 | 22.35 / 22.54 / 22.79 | 21.64 / 21.54 |
| `GPU_ACTIVE` | 12 744 / 12 871 / 12 725 | 13 779 / 13 399 |
| 无迭代器 | 3 116 / 3 136 / 3 094 | 3 905 / 3 790 |
| `CSHWIF0_WAIT_BLOCKED` | 6 007 / 6 059 / 5 993 | 7 963 / 7 736 |
| `MCU_ACTIVE` | 4 415 / 4 437 / 4 386 | 4 854 / 4 720 |

- **TOTK 默认配置每帧少约 6% 周期，帧率 +4.5%**（22.56 对 21.59），`skipped` 0–1。TOTK 整轮没有打出 “first buffer with a device address”。
- `vulkan_bdawrite`（trace 文件先建好）：拷贝写入和 compute 写入各 200 帧全对，trace 里 `bdapush stage=4 ... promoted=3 words=12`，日志里两个标志都置位，即门控在用到预载字的程序里自己打开；`PAN_G2_BDA_PUSH=0` 对照 `promoted=0`、全对。回归 36/36。
- LOR（979.2 MHz、DDR 锁定）59.99 / 59.98 fps，`GPU_ACTIVE` 15 739（exp111 是 15 814 / 15 738），不变。LOR 的 `CSHWIF0_WAIT_BLOCKED` 各轮之间在 61–78 和一万多之间跳，是队列绑到哪个接口的差别，不是性能信号。
- dmesg 0，属性、DDR、GPU 频率、LOR 的库都已还原。

另加 `PANVK_G2_DUMP_SPV=1`（`debug.mesa.panvk.g2.dump.spv`，默认关）：`vk_spirv_to_nir` 把每个翻译的模块写到 `Download/panvk-spv/<stage>-<hash>.spv`，并把哈希放进 shader 名字；`panvk_compile_nir` 往 `Download/panvk-spv/map.txt` 追加一行“阶段、二进制哈希、字节数、模块名”，哈希和 `PANVK_G2_DUMP_BIN` / `PANVK_G2_FS_PROFILE` 打出来的是同一个。只有没命中管线缓存的模块会经过这里。

**命令流开关在 TOTK 上没有收益**（`chain-totk-ni.sh`，exp111，412.8 MHz，`sgtotk/{n1,nfd,nfi,nlw,n2,nall}-cnt.json`）：`GPU_ACTIVE` 默认 13 339 / 13 080；`PANVK_G2_FLUSH_DEDUP=1` 13 068；`PANVK_G2_FRAG_IMPLICIT_INV=1` 13 215；`PANVK_G2_LAZY_WAITS=1` 14 507（`MCU_ACTIVE` 6 285，默认 4 600–4 700）；三个都开 14 111。前两个在噪声里，`LAZY_WAITS` 变差。

**HSR 预处理复测**（`chain-totk-hsr.sh` exp111、`chain113.sh` exp113；每帧，千；原厂是 2.57 的 `a412v1`）

| | 关 | `HSR=1` | `HSR=1` 只开带颜色和深度的 pass | 只开带颜色、无深度的 pass | 只开纯深度 pass | 原厂 |
|---|---:|---:|---:|---:|---:|---:|
| `FRAG_PRIMITIVES_OUT_PRE_PASS` | 0 | 67 | 60 | 6 | 0 | 58 |
| `FRAG_QUADS_HSR_BUF_EZS_UPDATE` | 0 | 7 530 | 1 445 | 5 714 | 0 | 2 300 |
| `FRAG_QUADS_HSR_BUF_KILLED` | 0 | 180 | 173 | 5 | 0 | 178 |
| `FRAG_PRIMITIVES_HSR_CULLED` | 0 | 7 | 6 | 1 | 0 | 6 |
| `FRAG_WARPS_PRE_PASS` | 0 | 792 | 768 | 0 | 2 | 141 |
| `FRAG_MAIN_PASS_STALLED_BY_PRE_PASS` | 0 | 35 532 | 26 960 | 6 742 | 156 | 5 135 |
| `FRAG_SHADER_THREADS` | 17 887 | 17 577 | 16 805 | 17 271 | 17 895 | 15 748 |
| `GPU_ACTIVE` | 12 744 – 14 100 | 14 176 | 12 525 | 12 288 | 12 965 | 8 798 |

- `PANVK_G2_HSR_PASS`（`debug.mesa.panvk.g2.hsr.pass`，exp113，配合 `PANVK_G2_HSR`）：0 所有 pass；1 带颜色附件；2 带颜色和深度 / 模板；3 带颜色、无深度；4 纯深度。
- 我们开 HSR 以后剔除的量和原厂一样（约 6–7 千图元、18 万 quad），所以**原厂比我们少的约 165 万线程不是 HSR 剔掉的**，来源没查到。
- 多出来的预处理 quad 是无深度的全屏 pass（6 千图元 571 万 quad，什么也剔不掉）。只开带深度的 pass 以后图元数、剔除数和原厂对上，但预处理里跑 shader 的 warp 是 768 对 141，主通道被卡 2 696 万对 513 万核周期。猜想是带 discard 的 draw：我们让它们 `hsr_can_cull`、`HSR_UPDATE_LATE`，预处理就得先跑 shader；没验证。
- 各档的 `GPU_ACTIVE` 都在默认的波动范围里（按每千三角形算 36.0–37.1），HSR 现在是不赚不赔，保持默认关。原厂抓包（`work/lor-tex98/vcap87/vendor-small`）里单个全屏 pass 的 `FLAGS_0` 是 `0x17808`（四个 HSR 位全开），draw 的 `DCD2` 是 `0x0f001000`，和我们开 HSR 时一样；`DCD0` 原厂 `0x04811003`、我们 `0x0481100b`（Pixel Kill 原厂 FORCE_EARLY，我们 WEAK_EARLY）。

**热点 shader 单独对原厂**（`chain-fsrun-totk.sh`，`vulkan_fsrun`，979.2 MHz、DDR 锁定，1920×1120，uniform 全零、默认纹理；每 pass 耗时取 9 个 pass 减 1 个 pass 再除以 8，两轮；原厂代码从 `sgfs/cap-*` 的快照里数非零字）

| 二进制（模块） | 权重 | 每 pass µs 原厂 | 我们 | 指令字 原厂 | 我们 |
|---|---:|---:|---:|---:|---:|
| `3a73c962`（`475519b1`，SMAA 权重） | 19.8% | 439 / 445 | 460 / 410 | 336 | 661 |
| `7d5010c1`（`35e1a81a`） | 13.2% | 226 / 235 | 262 / 236 | 385 | 448 |
| `9160acde`（`4eee7720`） | 4.7% | 169 / 175 | 202 / 187 | 约 137 | 160 |

- 六个热点 shader 都对上了模块（`sgtotk/spv/map.txt`）。这三个只读 `gl_FragCoord`，能单独跑；输出哈希两边一致。耗时是原厂的 1.0–1.15 倍，**不是游戏里发射指令 1.5 倍的来源**。uniform 全零时走哪条路径不保证和游戏里一样，这个结论只对这组输入成立。
- `3a73c962` 的条数差一倍是因为我们把搜索循环展开了（`TEX_SINGLE` 63 对 35，`BRANCH` 77 对 25），默认纹理下每个像素都走重路径，耗时相同。
- 原厂把带 `RelaxedPrecision` 的 shader 编成 16 位双通道指令（`FADD.v2f16`、`FMUL.v2f16`、`FMA.v2f16`、`MKVEC.v2i16`）。TOTK 的 123 个片元模块里只有 3 个带这个标记（`35e1a81a` 是其中之一），不是主因。
- 另外三个（`eee75a23`、`1ae1c032`、`522a3d75`）在 `vulkan_fsrun` 里跑不了：它们用了工具不提供的 set 1 资源，原厂驱动下 GPU 在地址 0 缺页（dmesg 20 行，只影响测试进程），`522a3d75` 有 5 个颜色输出。**不要再用原厂驱动这样跑它们。**
- 下一步用 `PANVK_G2_SKIP_FS_HASH` 逐个丢掉热点 shader 的 draw，量它们在游戏里各占多少周期（`chain-totk-skip.sh`）。

### 2.59 2026-12-11 TOTK：逐个丢掉热点 shader 量游戏内开销；UBO 读是唯一差一个量级的消息

**跳过链**（`chain-totk-skip.sh`，exp113，412.8 MHz、DDR 锁定，`PANVK_G2_SKIP_FS_HASH` 每次丢一个二进制的 draw，画面不对；`sgtotk/k*-cnt.json`；每帧，千；首尾两次不丢的基线 `GPU_ACTIVE` 12 711 / 12 722、`ITER_FRAG_ACTIVE` 7 519 / 7 583、`EXEC_ISSUE_SLOT_ANY` 189 445 / 189 443，`skipped` 0–5）

| 丢掉 | 静态权重（2.57） | 片元迭代器 | 发射指令 | 每线程约执行 | 其它 |
|---|---:|---:|---:|---:|---|
| `3a73c962`（SMAA 权重，672 条） | 19.8% | −191（2.5%） | −6.8 M（3.6%） | 51 条 | 绝大多数像素走提前退出 |
| `7d5010c1`（448 条） | 13.2% | −388（5.1%） | −16.0 M（8.5%） | 119 条 | 纹理过滤 −3.5 M |
| `7a11f887`（432 条） | 12.7% | −309（4.1%） | −22.8 M（12.0%） | 170 条 | CVT −4.2 M |
| `06684f3b`（512 条） | 10.4% | −653（8.6%） | −31.3 M（16.5%） | 337 条 | `ATTR_ISSUE` −2.5 M |
| `08eaafce`（1136 条，5 个输出） | 5.8% | −677（9.0%） | −17.2 M（9.1%） | 741 条 | `LS_MEM_WRITE_FULL` 1 410 → 633 |
| `9160acde`（160 条） | 4.7% | 约 0 | −6.1 M（3.2%） | 45 条 | |
| `10f0b1bc` | 3.6% | 约 0 | −1.2 M | | |
| `18033fcb`（每帧 7 个 draw） | 3.1% | −268 | −24.3 M（12.8%） | | `ATTR_ISSUE` −3.6 M；丢它会露出后面的几何，三角形少 4 万 |
| `33e794fd`（2080 条，9 万样本） | 2.6% | −586（7.7%） | −8.1 M（4.3%） | 约 1400 条 | 每条指令占的时间是别人的 3 倍 |

- **没有哪一个 shader 占大头**：九个加起来是片元迭代器的 41%（3.1 M / 7.55 M），却占发射指令的 71%（134 M / 189 M）。2.57 的“静态权重”（指令条数 × 样本数）不能当开销用：`3a73c962` 排第一，实际只占 2.5%；`33e794fd` 排第九，实际占 7.7%。
- **片元迭代器时间大约一半不随 shader 指令走**：各 shader 每 M 发射指令对应 0.014–0.028 M 片元迭代器周期（`08eaafce` 0.039，`33e794fd` 0.072）。按 0.02 算，189 M 条指令是 3.8 M，剩下约 3.7 M 是每 tile / 每 pass 的固定工作（预载、写回等）。原厂 120 M 条按同样的价是 2.4 M，固定部分约 2.95 M。也就是差的 2.2 M 里约 1.4 M 来自多发射的 69 M 条指令，约 0.75 M 来自别处。
- `08eaafce` 一个 shader 占了我们 `LS_MEM_WRITE_FULL` 的一半多（78 万次，原厂整帧 25 万）：它用满 64 个寄存器，是溢出到 TLS。
- 2.58 单独对过原厂的三个（`3a73c962`、`7d5010c1`、`9160acde`）合计只占发射指令的 15%。占 55% 的五个（`7a11f887`、`06684f3b`、`08eaafce`、`18033fcb`、`33e794fd`）都读 UBO，还没有和原厂对过。

**UBO 读**（412.8 MHz，exp113 默认对原厂，每帧）：`ATTR_ISSUE` 13.4 M 对 1.26 M（10.6 倍），`LS_MEM_READ_SHORT` 13.5 M 对 1.93 M（7 倍），`LS_MEM_READ_FULL` 1.31 M 对 0.08 M。这是两边唯一差一个量级的消息数。TOTK 的 shader 全用动态 UBO（`load_ubo`，资源表 0），每次读是一条 `LD_PKA`（一条属性消息加一次 LS 读）；原厂把这些值放进 FAU。LOR 上同类改动（`PAN_G2_BDA_PUSH`，LS 读 59 → 23 M）是 −7.1%（2.28）。

### 2.60 2026-12-11 TOTK：`PAN_G2_UBO_PUSH`（UBO 读搬进 FAU）有 −4.7% 指令，但屏障加宽把它吃掉；`7a11f887` 对原厂代码

**实现**（`3b1b0df`，默认关）：`PAN_G2_UBO_PUSH` 位 0 片元、位 1 顶点。句柄和偏移都是常量的 32 位 `load_ubo` 改成 `load_push_constant`，和 `PAN_G2_BDA_PUSH` 共用 `fau.promo[]`：每个 draw 由命令流在 VT 队列上把字从绑定的 buffer 拷进 FAU（`g2_promo_run_src()` 在录制时解出地址；动态 UBO 用 `dyn_bufs[].dev_addr` 加动态偏移，普通 UBO 读 set 的主机副本；范围之外补零）。带提升字的 shader 每个 draw 都重发 FAU，所以换 set 或动态偏移不会读到旧值。

**exp115**（`chain115.sh`、`chain117.sh`；回归默认和 `=3` 都是 36/36，dmesg 0；TOTK 412.8 MHz、DDR 锁定，每帧，千）

| | 默认 x1 / x2 | `UBO_PUSH=1` u1 / u2 | 加 `BDA_WIDEN_NEVER=1`（只测量）n1 / n2 |
|---|---:|---:|---:|
| fps | 22.97 / 23.11 | 22.43 / 21.48 | 23.02 / 23.50 |
| `GPU_ACTIVE` | 12 105 / 11 881 | 13 099 / 13 124 | 12 573 / 12 370 |
| `FRAG_SHADER_THREADS` | 16 625 / 16 303 | 16 912 / 16 844 | 17 758 / 17 417 |
| `GPU_ACTIVE` / 线程 | 0.728 / 0.729 | 0.775 / 0.779 | 0.708 / 0.710 |
| `EXEC_ISSUE_SLOT_ANY` / 线程 | 10.80 / 10.81 | 10.28 / 10.33 | 10.28 / 10.30 |
| `ATTR_ISSUE` | 12 572 / 12 371 | 5 485 / 5 648 | 5 845 / 5 725 |
| `LS_MEM_READ_SHORT` | 12 659 / 12 458 | 5 568 / 5 739 | 5 934 / 5 814 |
| `CSHWIF0_WAIT_BLOCKED` | 5 683 / 5 593 | 7 419 / 7 443 | 5 869 / 5 759 |
| `MCU_ACTIVE` | 4 238 / 4 142 | 4 709 / 4 697 | 4 462 / 4 425 |

- 提升统计（156 个片元 shader）：`load_ubo` 3264 个，常量句柄和偏移的 1998 个，提升 1200 个、2739 个字（其余受 FAU 余量限制）。属性消息和 LS 读少了 55%，每线程发射指令 −4.7%。
- **不加宽时每线程 `GPU_ACTIVE` −2.6%；带加宽 +6.5%**（VT 等 FRAG 从每秒 1456 次到 3788 次）。标题画面每帧线程数会差 ±4%，所以按线程归一。
- **加宽省不掉**（`bufwstat`、`chain116.sh` 的 dispatch 行）：每帧够条件加宽的屏障约 209 个；compute dispatch 约 51 次，其中约 30 次是 `vk_meta` 的 buffer copy（同一个 shader `7721496d`，4 / 8 / 12 组 × 64），也就是游戏每帧用 `CmdCopyBuffer` 上传约 30 次 uniform，其余约 20 个是各跑一次的 compute shader；带内存写的 draw 约 42 个。UBO 是 GPU 拷出来的，VT 上的预载必须等 compute 队列，而 compute 队列每帧又等 FRAG 83 次，等于把 VT 串到了 FRAG 后面。
- 截图：u2（`UBO_PUSH=1` 带加宽）那张背景全黑、只剩标题和菜单。`chain117.sh` 重跑五张（带加宽两张、只加宽、默认、不加宽各一张）背景都在，**没有复现，原因未定**：偶发读到旧 FAU 也会是这个样子。`UBO_PUSH` 要默认开之前必须先查清。
- `PANVK_G2_BDA_WIDEN_TRACK`（只在源队列记过写操作之后才加宽）写了、默认关、没验证：按上面的数，写操作每帧约 93 次，最多省一半加宽，抵不掉。**结论：`PAN_G2_UBO_PUSH` 保持关**。要拿到这 2.6–4.7%，得让小的 buffer copy 不经过 compute 队列，或者把片元的预载放到 FRAG 队列上做（增量渲染时 FAU 还没填的问题要先解决）。

**`7a11f887`（模块 `eee75a23`，占游戏内发射指令 12%）单独对原厂**（`chain116.sh`、`chain118.sh`，`vulkan_fsrun` 新加 `FSRUN_DYN_UBO` / `FSRUN_UBO_RANGE`，1920×1120，uniform 用浮点图案，979.2 MHz、DDR 锁定；每 pass µs 取 9 个 pass 的最小值除以 9，两轮；输出哈希各配置一致，但零 uniform 和图案 uniform 的哈希也一样，画面是常数，不能当正确性验证）

| 配置 | 指令条数 | 每 pass µs |
|---|---:|---:|
| 原厂 | 264 | 369 / 377 |
| 默认 | 396 | 614 / 624 |
| `PAN_G2_UNIFORM_IF=0`（16、32 结果相同） | 338 | 501 / 512 |
| `PAN_G2_ISEL=511`（加 `FCLAMP`） | 394 | 621 / 618 |
| `PAN_G2_ISEL=131071`（全部位） | 382 | 604 / 603 |
| `UNIFORM_IF=0` 加 `ISEL=131071` | 324 | 496 / 495 |
| `PAN_G2_HOIST=1` | 396 | 628 / 623 |
| `UNIFORM_IF=0` 加 `UBO_PUSH=1` | 318 | 455 / 458 |
| 三个都开 | 316 | 453 / 452 |

- 这个 shader 是 12 次 `texelFetch` 的滤波，每次取样前有一个 `if (uniform 标志) 坐标 = uint(float(坐标 + 0.5) * 比例)`。`PAN_G2_UNIFORM_IF=8` 把这 12 个条件相同的 if 都留成了分支：25 个 `BRANCHZ`、36 个 `MOV`，换算做了 24 份（`U32_TO_F32` 28、`F32_TO_U32` 26）。原厂全拍平成 `CSEL`，换算合并成 8 份，整个 shader 只有 1 个分支。
- 原厂代码（`sgfs2/run-eee75a23/kick-6-map-13.bin`，264 字）里没有一条 UBO 读，34 个 uniform 字全在 FAU；`(x + 0.5) * s` 写成 `FMA x, s, 0.5s`，`0.5s` 是预先算好的 FAU 字；有 20 条我们的 `isa-v15.xml` 解不出的三源指令（操作码 `0x1f8`，出现在 min / max 的位置）。
- 原厂的 `vulkan_fsrun` 快照要带 draw 才有片元代码（`FSRUN_COMPILE_ONLY=1` 抓不到），现成的 `v15_disasm.py` 目录模式遇到解不出的字会把 shader 切断，要按非零字段落找。

### 2.61 2026-12-12 TOTK：原厂消掉了 shader 自带的 `x * w * (1/w)` 和展开的三输入逻辑；`PAN_G2_FOLD_FRAG_W`、`PAN_G2_LUT3` 默认开；`UNIFORM_IF` 阈值、三输入 min/max、不发 `ATEST`

脚本和数据在 `work/lor-if104/`（`chain119.sh`–`chain126.sh`、`replay-*.sh`、`sgtotk/c119`、`c124`、`c125`、`c126`、`sgfs3`、`sgfs5`、`dis/`）。构建：exp118（min/max3、`NO_ATEST`）、exp119（加两个新 pass，默认关）、exp120（两个新 pass 默认开）。

**其余四个热点模块对原厂**（`chain120.sh`，exp115，`vulkan_fsrun.img`；原厂代码用 `va_v15_isa` 解）：

| 模块 | 我们（默认）| 原厂 | 备注 |
|---|---|---|---|
| `5f0fa05c` | 148 | 81 | 输出与原厂逐位相同 |
| `1ae1c032` | 463 | 284 | fsrun 下原厂输出是常数（我们与 lavapipe 一致），见下 |
| `522a3d75` | 1172 | 643 | 同上 |
| `c4c0d3cf` | 2017 | 1184 | 同上 |

**逐条对 `5f0fa05c` 找到两处**：

- **`(x * gl_FragCoord.w) * (1.0 / gl_FragCoord.w)`**。Switch 重编译出来的片元 shader 对每个 varying 分量都这样写（SPIR-V 里就是：`OpFMul attr, FragCoord.w` 再乘 `OpFDiv 1.0, FragCoord.w`）。我们照做：每个分量两条 FMA，外加一条 `FRCP` 和一次 `LD_VAR_SPECIAL frag_w`；原厂代码里完全没有，纹理坐标直接用 `VAR_TEX_SINGLE`。
- **三输入逻辑写成积之和**。`a | b | c` 在 SPIR-V 里是 7 个 AND 项用 OR 连起来（Switch 的 LOP3 按真值表展开），我们 16 条 `LSHIFT_AND / LSHIFT_OR / MUX`，原厂几条 `OR`。

**实现**（`d708542` 加默认值提交，`pan_nir_lower_var_special.c`、`pan_nir_g2_lut3.c`，都进编译器缓存 key，只对 v15）：

- `PAN_G2_FOLD_FRAG_W`（`debug.mesa.pan.g2.fold.frag.w`，**默认 1**）：`(x*w)*(1/w)`、`(x*(1/w))*w`、`(x*w)/w` 折成 `x`，`w` 必须是 `gl_FragCoord.w`（`load_frag_coord_w`、`load_frag_coord.w`、`load_var_special_pan` 的 FRAG_W），带 exact 标记的指令不动。在 `bifrost_postprocess_nir`（`pan_nir_lower_var_special_pan` 之后）和 `pan_shader_compile` 开头各跑一次，后一处让回放的 dump 也生效。对光栅化出来的片元 `w` 有限且非零，差别只在舍入。
- `PAN_G2_LUT3`（`debug.mesa.pan.g2.lut3`，**默认 1**）：以 `iand / ior / ixor / inot / bitfield_select` 为内部结点、至多三个叶子的表达式，用 0xF0 / 0xCC / 0xAA 代入求出 8 位真值表，按预先搜好的 256 项最短表达式重建；只有比会死掉的指令数少才替换。非 0 / ~0 的常量先当叶子，超过三个叶子时改成“带这种常量的运算整体当叶子”（`x & 0xfc` 算一个输入）。逐位恒等，对任何输入都精确。
- 构建脚本只带 `git diff HEAD`：新文件要先 `git add -N`，否则 WSL 那边 meson 找不到。

**离线回放**（`replay-fw.sh`、`replay-lor.sh`）：

| 语料 | 折叠 | 逻辑重建 | 两项 |
|---|---|---|---|
| TOTK 157 个片元 shader（67 918 条）| 115 个命中，−3.52%，FMA −7.9% | 13 个命中，−0.34%，CVT −0.73%，没有变长的 | −3.84% |
| LOR 4579 个片元变体（2 751 128 条）| — | — | 3 个命中，−6 条，没有变长的 |

`5f0fa05c`（回放里是 fs-90）155 → 112；命中折叠的 shader 中位数 −12.7%，最多 −34%。回放里另有 3 个 LOR 小 shader 在默认配置下就失败（`fs-195/310/379`），与这次改动无关。

**上机**（`chain124.sh`，exp119）：

- 用例 `fsrun_fragw`（24 → 13 条）、`fsrun_lut3`（71 → 39 条）图像不变，且与原厂逐位相同；四个热点模块和 `eee75a23` 的图像在各档下都不变。指令数：`5f0fa05c` 148 → 105，`1ae1c032` 463 → 438，`522a3d75` 1172 → 1157，`c4c0d3cf` 2017 → 1882，`eee75a23` 384 → 378。
- `regress` 默认、三项全开（折叠、逻辑、`NO_ATEST=1`）都是 36/36，dmesg 0。
- TOTK 标题场景 412.8 MHz、DDR 锁最高档，各自预热，`skipped` 0–1。标题场景每次运行的 quad 数差 ±3%，所以按每 quad 比：

  | 每 quad | x1 / x2（默认）| f1 / f2（折叠）| l1 / l2（加逻辑）| a1 / a2（再加 `NO_ATEST=1`）| 原厂 |
  |---|---|---|---|---|---|
  | fps | 22.42 / 22.81 | 23.23 / 23.07 | 22.73 / 22.97 | 23.01 / 23.00 | 27.7 |
  | `GPU_ACTIVE` | 0.5402 / 0.5382 | 0.5275 / 0.5273 | 0.5328 / 0.5287 | 0.5307 / 0.5336 | 0.349 |
  | 指令发射 | 8.02 / 8.00 | 7.66 / 7.66 | 7.66 / 7.61 | 7.58 / 7.59 | 4.77 |
  | FMA | 1.473 / 1.469 | 1.349 / 1.349 | 1.362 / 1.353 | 1.359 / 1.354 | 1.134 |
  | CVT | 1.329 / 1.326 | 1.320 / 1.320 | 1.299 / 1.293 | 1.272 / 1.273 | 0.545 |
  | SFU | 0.114 / 0.114 | 0.102 / 0.102 | 0.103 / 0.102 | 0.102 / 0.103 | — |

  折叠：`GPU_ACTIVE` −2.2%，指令 −4.4%，FMA −8.3%，SFU −11%。逻辑重建：CVT −2%，时间在噪声内。`NO_ATEST=1`：指令再 −1%，时间看不出；统计 `noatest=4189–4774/a2c0/late0`（每秒 draw 数里约 65% 的 shader 没有 ATEST，没有 alpha-to-coverage 开着或 late ZS 的）。
- `5f0fa05c` 单跑计时各档都是 1640–1650 µs（原厂 1598），这个 shader 的耗时不在指令上。
- **默认开之后**（exp120，`chain126.sh`）：两个用例默认 13 / 39 条、关掉 24 / 71 条，图像相同。LOR `u11_0_scrw`（979.2 MHz、DDR 锁定）默认对两项都关：每帧 `GPU_ACTIVE` 15 712 / 15 828 对 15 728 / 15 775，`EXEC_ISSUE_SLOT_ANY` 439.1 / 439.4 M 对 438.5 / 439.0 M，59.99 / 60.00 对 59.98 / 59.98 fps，没有差别（LOR 的 shader 不命中）。
- **截图的明暗大体随时间走**（`chain125.sh`）：默认和开关各两次、每 8 秒截一张，左上墙面亮度随时间 13 → 36 → 40 → 42 → 27 → 59 → 32 → 42 → 24 → 60，开关下 11 → 35 → 37 → 42 → 24 → 54 → 34 → 43 → 29 → 60。`chain124` 里同一配置的两张也差一倍，还有一张接近全黑，所以单张截图不能当证据。但有三个时刻两组之间差 4–7，比同组两次的差大：约 52 秒 27.9 / 27.0 对 24.0 / 21.5，约 63 秒 59.4 / 59.2 对 53.9 / 51.5，约 97 秒 24.6 / 24.2 对 28.8 / 28.2。可能是开关那组帧率高 1–3%、动画按帧推进造成的相位差，**没有证实**（`chain127.sh` 在 44–74 秒每 2 秒截一张来区分平移和变形）。正确性的依据是 fsrun 的模块图像、用例和 `regress`，不是这些截图。2.60 的 u2 黑底多半也是时间造成的。

**`PAN_G2_UNIFORM_IF` 阈值**（`chain119.sh`，exp115）：TOTK 每线程 `GPU_ACTIVE` 默认（8）0.719 / 0.721，16 是 0.715 / 0.716（−0.6%），0 是 0.709 / 0.704（−1.6%）；指令 −2.2% / −3.0%。LOR `u11_0_scrw` 8 对 16：每帧 `GPU_ACTIVE` 15.75 M 对 15.69 / 15.70 M，没有差别（`ld1` 的计数文件是坏的，只有一轮基线）。默认值没动。同一条链的 `barrier.skip=1`（只测量）：25.06 fps，每线程 `GPU_ACTIVE` 0.581（−19%），这是跨队列等待的上限。

**三输入 min / max**（`PAN_G2_ISEL` 位 17，默认关）：v15 的 `dst32_operands3cmp` 类（opcode1 = 3）里 opcode2 = 1 是 `FCLAMP`，0 是 min3，3 是 max3。`fsrun_minmax3` 上位 17 图像不变、157 → 147 条，位 18（交换两个操作码）图像改变，映射是对的。TOTK 回放 −0.21%，没上游戏量。这个用例和 `tiles_clamp` 的默认图像与原厂不同（含 NaN 的 min/max 和超越函数），不是这次引入的。

**不发 `ATEST`**（`PAN_G2_NO_ATEST`，默认关）：位 0 无 discard 的 shader 不发，位 1 有 discard 的也不发，位 2 只在管线状态确定 alpha-to-coverage 关且非动态时生效，位 3 有 discard 的把 `ATEST` 提到最后一个 discard 之后。原厂旧抓包 23 个片元 shader 里 22 个没有 `ATEST`。用例图像在 1 / 3 / 9 下都不变。TOTK 上没有可测的时间收益，先不开。

**纹理探针**（`chain122.sh`，`fsrun_tx_*.frag`，乱序坐标）：2D、gather、2D 数组、阴影比较、`textureSize` 两个驱动图像逐位相同、耗时相同；cube 有 18–19 个像素差 1 个 half 的最低位。

**fsrun 下三个模块与原厂输出不同：我们是对的**（`lvp-mod.sh`：主机上用同一个 `vulkan_fsrun.c`、同样的 SPIR-V、顶点 shader 和 UBO 图案跑 lavapipe，256×256）。`1ae1c032`、`522a3d75`、`c4c0d3cf` 我们与 lavapipe 只差舍入（平均 1–4e-4，`1ae1c032` 个别像素最多 0.024），原厂是整屏常数、与 lavapipe 平均差 0.02–0.32。`5f0fa05c` 三边都是全 0（不能当证据）。纹理探针 2D / 数组 / cube 上我们和原厂与 lavapipe 的差相同（最低位）。所以原厂在这个测试里没读到 fsrun 给的 UBO 或 varying（原因没查，是测试程序和原厂驱动之间的事），2.58–2.61 里这三个模块的原厂 fsrun 计时不能用；`1ae1c032` 我们每遍 11–12 ms 正好是乱序采 1920×1120×4 数组纹理的耗时（探针里两边都是 11.6 ms）。

### 2.62 2026-12-12 TOTK 差距按时段拆开；屏障等待按对量；`PAN_G2_UBO_SPEC`；跨队列等待改用共享 scoreboard（`PANVK_G2_BARRIER_SB`）

脚本和数据在 `work/lor-if104/`（`chain127.sh`–`chain130.sh`、`sbprobe.sh`、`perquad.py`、`replay-spec.sh`、`sgtotk/c127`、`c129`、`c130`）。构建：exp120（= `b98aa39`）、exp121（加 `UBO_SPEC`）、exp126（加 `BARRIER_SB`）。

**TOTK 差距按互不重叠的时段拆**（`chain127.sh`，exp120 默认 x1 对原厂 v1，412.8 MHz、DDR 锁定，每 quad；`perquad.py` 直接出这张表）：

| 每 quad | 我们 | 原厂 | 占差距 |
|---|---:|---:|---:|
| `GPU_ACTIVE` | 0.535 | 0.349 | 0.186 |
| `ITER_FRAG_ACTIVE` | 0.312 | 0.213 | 53% |
| 没有迭代器在跑（`GPU_ACTIVE − GPU_ITER_ACTIVE`） | 0.135 | 0.076 | 32% |
| `ITER_TILER_ACTIVE` | 0.075 | 0.047 | 15% |
| 迭代器重叠 | 0.028 | 0.035 | 原厂不靠重叠 |
| `MCU_ACTIVE` | 0.190 | 0.094 | |
| `CSHWIF0_WAIT_BLOCKED` | 0.246 | 0.011 | |

原厂四路 CSHWIF 各开 0.26–0.285，我们三路（0.30 / 0.05 / 0.08）。

**屏障等待按对去掉**（`PANVK_G2_BARRIER_SKIP_PAIRS`，不安全、只测量；每 quad `GPU_ACTIVE` / 无迭代器 / `MCU_ACTIVE`）：

| 配置 | fps | `GPU_ACTIVE` | 无迭代器 | MCU |
|---|---:|---:|---:|---:|
| 默认 x1 / x2 | 23.37 / 22.93 | 0.5352 / 0.5335 | 0.1349 / 0.1340 | 0.190 / 0.189 |
| 全部去掉（`BARRIER_SKIP=1`） | 25.32 | 0.4234 | 0.0833 | 0.120 |
| VT←FRAG（位 1） | 23.95 | 0.5049 | 0.1238 | 0.176 |
| VT←计算（位 2） | 23.35 | 0.5244 | 0.1269 | 0.183 |
| FRAG←VT（位 3） | 23.30 | 0.5308 | 0.1332 | 0.188 |
| FRAG←计算（位 5） | 23.66 | 0.5234 | 0.1256 | 0.181 |
| 计算←VT（位 6） | 23.31 | 0.5279 | 0.1292 | 0.177 |
| 计算←FRAG（位 7） | 23.92 | 0.5177 | 0.1251 | 0.181 |

- 没有哪一对占大头。每次 `SYNC_WAIT` / `SYNC_ADD` 固件都要把队列从硬件接口上摘下来再挂回去，代价按次数算。
- 全部去掉时迭代器重叠升到 0.132，那是不安全的并行，不是目标。能追的是无迭代器时间：0.135 → 0.083，约占 `GPU_ACTIVE` 的 10%。
- **LOR 上同样的上限**（`chain129.sh`，exp121，979.2 MHz、DDR 锁定，每帧 M）：默认 ld1 / ld2 15.76 / 15.73，`BARRIER_SKIP=1` lb1 / lb2 15.24 / 15.26（−3.2%）；无迭代器时间 1.38 → 0.92（原厂 0.86），`MCU_ACTIVE` 1.91 → 1.45（原厂 0.82）。也就是 LOR 的无迭代器差距几乎全是屏障等待；去掉以后是原厂的 1.062 倍。
- **屏障加宽在 LOR 没有可测代价**（`chain127.sh`，`BDA_WIDEN_NEVER`，每帧 K）：nd1 / nd2 15 705 / 15 720，nn1 / nn2 15 756 / 15 754。所以“把 FAU 预载搬到 FRAG 队列”这条线可以放下（TOTK 上限 2.6%）。

**原厂怎么排队列**（`work/vendor-snap/totkb-vendor-decoded.txt`，合成用例的抓包，6 个队列）：整份抓包没有一条 `SYNC_WAIT`，每个 ring 结尾一条 `SYNC_ADD32.error_propagate.system.defer_indirect`。跨队列顺序全走共享 scoreboard，每个有序对一个 entry：entry 1 是 VT→FRAG（每个 pass VT 上 3 条 `SHARED_SB_INC.defer_indirect`，FRAG 上 3 条 `SHARED_SB_DEC`），entry 2–6 是其余队列对；源一侧 `SHARED_SB_INC.defer_immediate #0xfffc, #entry`（挂在 slot 2–15 上，源队列自己不停），等待一侧 `SHARED_SB_DEC #entry`。同一个 entry 上最多见到 3 个未取的 INC。

**`PAN_G2_UBO_SPEC`**（`d1595bd`，默认 0；`debug.mesa.pan.g2.ubo.spec`，进编译器 key）：`nir_opt_peephole_select` 不拍平 `if (c) v = load_ubo(常量, 常量)`，因为 `load_ubo` 没有 `ACCESS_CAN_SPECULATE`。开关在 `bi_optimize_nir` 里先给这类读打上标记。位 0 片元、位 1 其它阶段、位 2 只标 shader 里读了不止一处的字。

- **越界安全是测出来的**：`fixtures/fsrun_uboob.frag` 把描述符 range 缩到 64 字节再读第 640 字节（`FSRUN_UBO_RANGE=64`），我们和原厂的图一致、与完整 range 的图不同，dmesg 无 fault，说明 `LD_PKA` 按描述符大小截断。lavapipe 在这个用例上不截断，不能当参照。
- `fixtures/fsrun_ubospec.frag` 46 → 32 条，图与原厂一致。回归带 `=3` 36/36。
- 离线回放 TOTK 157 个：`=1` 指令 −0.38%、CVT −1.86%，33 个变小、2 个变大（`fs-82` 4841 → 5289，溢出 1057 → 1317）；`=5` 指令 −0.59%、CVT −1.35%，`fs-82` 5014。LOR 4579 个 −0.01%。
- 模块五遍叠画计时（979.2 MHz）：`c4c0d3cf` 1882 → 1840 条，−4%；`522a3d75` 1157 → 1151 条，+2–3%。
- **游戏里变差**（`chain129.sh`，TOTK 每 quad，d1 / d2 默认对 s1 / s2 `=1`）：`GPU_ACTIVE` 0.5266 / 0.5321 对 0.5365 / 0.5365（+1.3%），`ATTR_ISSUE` 0.554 / 0.561 对 0.596 / 0.599（+7%），`EXEC_INSTR_CVT` 不变。拍平以后原来被分支跳过的 UBO 读每个片元都执行。LOR 同样：`ATTR_ISSUE` 13.8 → 15.2 M，`GPU_ACTIVE` 15.74 → 15.78 M。**结论：保持 0。** 这条路不解释 `LD_PKA` 多出来的部分；重复读要靠提升到公共支配块，或者搬进 FAU（2.60）。

**截图序列**（`chain127.sh`，默认对折叠 / 逻辑关，45–70 s 每 2 s 一张，裁掉右 15% 后的平均亮度）：50 s 落在淡入上（24.7 对 12.8），其余各点差 1–4（59 s 55.5 对 54.1，64 s 57.7 对 56.4）。每档只有一轮，按墙上时间对齐，只能说**与相位差一致**，不算已验证画面一致。要证实得按帧号对齐。

**`PANVK_G2_BARRIER_SB`**（`f9f3954`，`debug.mesa.panvk.g2.barrier.sb`）：屏障的跨队列等待照原厂的办法改走共享 scoreboard。

- **做法**：每个有序队列对一个 entry（`2 + src*2 + (dst > src ? dst-1 : dst)`，即 2–7；entry 1 仍是 tiling 的 VT→FRAG）。源队列在发信号的位置 `SHARED_SB_INC`，等待方 `SHARED_SB_DEC`，不再读写子队列的 sync object。相对同步点照常计数，所有“等某子队列 sync object”的地方（`emit_barrier_insert_waits`、`g2_flush_lazy_waits`、`g2_quiet_emit_extra`、`wait_finish_tiling` 的非 tiler 路径）先走 `g2_sbw_wait()`。
- **没有令牌可取的等待**（`QUIET_SKIP` 等旧同步点的那种）在源队列当前位置现放一个，挂在全部迭代器 slot 上。
- **选项值 N 是一个 entry 里最多留几个未取的令牌**（原厂抓包里见过 3 个）。等待方把等待推迟了的时候，源队列再放之前先让它把旧的取掉。条件屏障（`finish_queries`）里的等待改成无条件发。每个命令缓冲结束时 `g2_sbw_drain()` 把各 entry 清空；`g2_sbw` 状态和 `relative_sync_point` 在 `flush_sync_points()` 同一处清零，所以 `CmdExecuteCommands` 前后不会拿旧值跳过等待。
- **固件的一条限制**（exp125，`sbprobe.sh`）：立即模式的 `SHARED_SB_INC` 掩码为 0 是 `FATAL_CS_INVALID_INSTRUCTION`（`EXCEPTION_DATA` 0x1e 就是这条指令的操作码）；掩码 1、4、0xfffc 都通过，entry 0、6、7 都通过。没有可挂 slot 的令牌挂在 LS slot 上。调试旋钮 `PANVK_G2_BARRIER_SB_MASK`（给每个令牌的掩码再并上这些 slot）、`PANVK_G2_BARRIER_SB_E7`（compute→FRAG 换用的 entry）留着。
- **统计**：`sbwstat per_s token= dec= ondemand= covered= cap= over= block= end= e7=`。`block`（INC 或 DEC 录进了条件块）和 `over`（超过 N 又取不掉）必须是 0，`token` 应等于 `dec`。

**exp126 验证**（`chain130.sh`，开关用属性打开）：

- `vulkan_tiles`（1920×1308、9 pass）、`vulkan_bdawrite` compute 路径 4000 帧：token = dec，`block` / `over` 0，`e7` 每秒 740（compute→FRAG 的 entry 实际跑到），无坏帧。回归带 `=3`、`=1`、`=8` 都是 36 / 36。
- TOTK 带诊断一轮：每秒 4250 个 pass、6100 个屏障，令牌 8900 个（现放的 1150 个，上限触发 385 次），`block` / `over` 0。
- **TOTK**（412.8 MHz、DDR 锁定，每 quad，d = 默认，b = `=3`，ps = 2.62 上表的全部去掉，v1 = 原厂）：

  | 每 quad | d1 / d2 | b1 / b2 | ps | v1 |
  |---|---:|---:|---:|---:|
  | fps | 22.76 / 22.99 | 23.50 / 23.84 | 25.32 | 27.7 |
  | `GPU_ACTIVE` | 0.5288 / 0.5320 | 0.4934 / 0.4859 | 0.4234 | 0.3494 |
  | 无迭代器 | 0.1332 / 0.1349 | 0.0943 / 0.0920 | 0.0833 | 0.0762 |
  | `ITER_FRAG_ACTIVE` | 0.3084 / 0.3093 | 0.3112 / 0.3070 | 0.3165 | 0.2125 |
  | 迭代器重叠 | 0.0265 / 0.0270 | 0.0278 / 0.0274 | 0.1321 | 0.0347 |
  | `MCU_ACTIVE` | 0.1880 / 0.1895 | 0.1136 / 0.1111 | 0.1200 | 0.0945 |

  `GPU_ACTIVE` −7.7%，无迭代器时间 −31%，`MCU_ACTIVE` −41%。迭代器重叠没变，说明等待照常生效；省下的是固件摘挂队列的时间。
- **LOR**（979.2 MHz、DDR 锁定，每帧 M）：

  | 每帧 M | ld1 / ld2 | lb1 / lb2 | `BARRIER_SKIP=1` | 原厂 |
  |---|---:|---:|---:|---:|
  | `GPU_ACTIVE` | 15.73 / 15.76 | 15.31 / 15.26 | 15.25 | 14.36 |
  | 无迭代器 | 1.383 / 1.388 | 0.863 / 0.877 | 0.908 | 0.86 |
  | `ITER_FRAG_ACTIVE` | 13.85 / 13.87 | 13.91 / 13.84 | 13.84 | 12.87 |
  | `MCU_ACTIVE` | 1.94 / 1.94 | 1.12 / 1.15 | 1.44 | 0.82 |

  `GPU_ACTIVE` −2.9%，到了全部去掉等待的水平；无迭代器时间与原厂持平。LOR 剩下的差距（1.065 倍）都在片元迭代器里。`CSHWIF0_WAIT_BLOCKED` 在同一配置的两轮之间能差 13.6 M 对 0.08 M（看片元队列落在哪一路 HWIF），不要拿它归因。
- 步骤 2 的每 pass 计时没有记下来（脚本把那一行截断了）。dmesg 只能回看约 13 分钟，`chain130.sh` 的判据也没有包含 `CS FATAL`；各用例自己的结果（PASS、无坏帧、fps 正常）是这一轮没有 fault 的依据。`chain131.sh` 起把 `CS FATAL` 加进判据并缩短检查间隔。

**默认值：`PANVK_G2_BARRIER_SB` 3、`PANVK_G2_IRD` 27**（exp127 只改前者，exp128 两个都改；`chain131.sh`、`chain132.sh`）

- **`IRD` 位 4 现在有收益**。它让有等待者的屏障也不排空片元队列，信号挂在片元迭代器上异步发。2.11 用推迟的 `SYNC_ADD` 发信号，固件时间和省下的排空差不多（LOR 无变化，TOTK −3%）；信号换成令牌以后这份代价没了。
- **exp127，TOTK 每 quad**（d = `barrier.sb=0`，b = 不设属性，i = 加 `ird=27`，p = 加 `PAN_G2_UBO_PUSH=1`）：

  | 每 quad | d1 / d2 | b1 / b2 | i1 / i2 | p1 / p2 |
  |---|---:|---:|---:|---:|
  | fps | 23.21 / 23.41 | 24.46 / 23.64 | 24.12 / 24.53 | 22.96 / 23.88 |
  | `GPU_ACTIVE` | 0.5317 / 0.5294 | 0.4870 / 0.4875 | 0.4862 / 0.4858 | 0.5015 / 0.5000 |
  | 无迭代器 | 0.1327 / 0.1321 | 0.0913 / 0.0906 | 0.0910 / 0.0897 | 0.1052 / 0.1033 |
  | `ITER_FRAG_ACTIVE` | 0.3109 / 0.3096 | 0.3085 / 0.3092 | 0.3085 / 0.3087 | 0.3056 / 0.3056 |
  | `MCU_ACTIVE` | 0.1877 / 0.1869 | 0.1104 / 0.1096 | 0.1094 / 0.1084 | 0.1199 / 0.1180 |
  | `ATTR_ISSUE` | 0.557 / 0.554 | 0.556 / 0.559 | 0.550 / 0.554 | 0.247 / 0.245 |

  默认开复现了 exp126 的结果（−8.2%）。`ird=27` 在 TOTK 持平（片元队列排空每秒 1980 → 930 次，但时间不变），不再是 −3%。**`UBO_PUSH=1` 仍然更差**（+2.8%）：属性消息少了 56%、片元迭代器 −1%、tiler −7%，但加宽多出来的等待让无迭代器时间多 0.013、迭代器重叠从 0.027 掉到 0.019。保持 0。
- **exp127，LOR 每帧 M**（ld = `barrier.sb=0`，lb = 不设属性，li = 加 `ird=27`；lb2 的计数器文件是空的）：

  | 每帧 M | ld1 / ld2 | lb1 | li1 / li2 | 原厂 |
  |---|---:|---:|---:|---:|
  | `GPU_ACTIVE` | 15.73 / 15.72 | 15.25 | 14.53 / 14.58 | 14.36 |
  | 无迭代器 | 1.371 / 1.385 | 0.881 | 0.531 / 0.537 | 0.86 |
  | `ITER_FRAG_ACTIVE` | 13.87 / 13.83 | 13.83 | 13.51 / 13.56 | 12.87 |
  | `MCU_ACTIVE` | 1.90 / 1.93 | 1.15 | 1.04 / 1.04 | 0.82 |
  | 三路 `CSHWIFn_ENABLED` | 0.08 / 3.3 / 13.9 | 14.9 / 14.5 / 14.1 | 14.2 / 13.8 / 13.5 | 四路各 13–13.8 |

  两项一起 −7.5%，**LOR 每帧 14.55 M，原厂 14.36 M（1.013 倍）**。三路 HWIF 现在都常开，和原厂的用法一样；`ird=27` 让片元那一路的 `WAIT_BLOCKED` 从 13.6 M 降到 1.6 M。片元中断时间没有变（2.11 担心的那一项）。带 `ird=27` 的每一轮系统调频器给 `gpufreq_top` 的标称值都是 854 MHz（其余轮 979），核心锁在 979.2。计数器不在 854 MHz 的时钟上：这几轮 `GPU_ACTIVE` 每秒 14.58 M × 60 = 875 M 周期，已经超过 854 M。标称值变低是系统看到负载降了。
- **正确性**：exp127 回归不设属性和带 `ird=27` 都是 36 个 PASS、0 个 FAIL（`chain131.sh` 打印的 “24 / 36” 是计数表达式漏了带计时的行）；`vulkan_tiles`、`vulkan_bdawrite` 4000 帧带 `ird=27`：token = dec、`block` / `over` 0、无坏帧；TOTK 带诊断一轮令牌配平。TOTK 的 d1 / b1 / i1 和 LOR 的 ld1 / lb1 / li1 截图画面完整（标题背景、场景都在；只看了有没有缺东西，没有逐像素比）。每段之后查 dmesg（含 `CS FATAL`）都是 0。
- **exp128（两个默认值都改，不设属性）**（`chain132.sh`）：回归 36 个 PASS、0 个 FAIL；`vulkan_bdawrite` 三种路径各 2000 帧无坏帧；dmesg 0。TOTK 每 quad `GPU_ACTIVE`：旧默认（`barrier.sb=0`、`ird=11`）o1 0.5307，新默认 n1 / n2 0.4899 / 0.4842（−8.2%），fps 23.40 对 24.05 / 24.13，`skipped` 0。LOR 每帧：旧默认 lo1 15.75 M，新默认 ln1 / ln2 14.58 / 14.59 M（−7.4%，原厂的 1.016 倍），无迭代器 1.38 → 0.53 M，`MCU_ACTIVE` 1.91 → 1.04 M。
- **LOR 带诊断一轮**（`lordiag133.sh`，exp128）：每秒 6780 个 pass、11 750 个屏障，令牌 10 430 个（现放 1856 个，上限触发 2100 次：计算队列在 LOR 里不录东西，令牌到 3 个就由它取掉），22 万个令牌 token = dec，`over` / `block` 0，dmesg 0。
- **还直接等子队列 sync object 的地方**：没有。`panvk_instr_sync64_wait` 四处（`panvk_vX_cmd_buffer.c` 三处、`panvk_vX_cmd_draw.c` 一处）都先走 `g2_sbw_wait()`；`PANVK_CSF_BARRIER_WAIT`（precomp）只等自己的 slot；`panvk_vX_cmd_event.c` 和 tiler ringbuf 等的是别的对象。dispatch 的 `PANVK_CSF_BARRIER_SYNC` 和 pass 结尾的信号仍然写 sync object 并加相对同步点，没有对应令牌；等这种同步点的一方走“现放一个”的路径。
- **回退**：`debug.mesa.panvk.g2.barrier.sb=0`、`debug.mesa.panvk.g2.ird=11`。
- **平板现状（2026-12-12）**：LOR 选中的驱动槽（目录名仍是 `panvk-mali-g2-vtnowait-8a1dd93-cd5aea84`）里的库已原位换成 exp128（md5 `d9e6ecb3…`，meta 的 name 改成 `PanVK Mali-G2-exp128-74dcc07`），换完后启动过一次，日志和 `/proc/<pid>/maps` 确认加载的是它。上一个库在 `/data/local/tmp/mali-g2/lor-prev-8a1dd93.so`，meta 在 `lor-prev-8a1dd93-meta.json`；`lor-orig.so`（链脚本还原用）现在是 exp128。TOTK 应用里用户选的驱动（`panvk-mali-g2-hsr-cbb43fc-b5eaa811`）没动。`drv/` 只留 exp120、exp128；同步目录 `drv/` 只留这两个 zip。exp128 的包是 `work/builds/exp128/panvk-mali-g2-exp128-f9f3954-9f1fe3a2.zip`（`f9f3954` 加未提交的默认值改动，源码等于 `74dcc07`；从 `74dcc07` 干净重编的库 md5 不同，没上过机，没保留）。
- **没覆盖到的**：secondary command buffer 路径只有读代码的结论（上面“同一处清零”），两个游戏和回归可能都没走到；令牌计数器的位宽不知道，靠 N = 3 的上限和 `over` 统计兜着；源队列出错时等待方拿不到错误（整个 group 会被内核终止）；2.3 记过的 tiler OOM 卡在 `SHARED_SB_DEC` 的情形对这些 entry 同样成立。

**这一节之后 TOTK 剩下的差距**（每 quad，新默认对原厂）：`GPU_ACTIVE` 0.487 对 0.349（1.39 倍，差 0.138）；片元迭代器 0.309 对 0.213（占 70%），tiler 迭代器 0.074 对 0.047（19%），无迭代器 0.089 对 0.076（9%）。片元线程 0.746 对 0.626（多 19%），CVT 1.30 对 0.545，`ATTR_ISSUE` 0.556 对 0.050。LOR 剩下的全在片元迭代器（13.57 对 12.87 M）。

### 2.63 2026-12-12 TOTK：帧时间 = 游戏线程 CPU + 等 GPU；按帧计的在途上限（`PANVK_KBASE_INFLIGHT_FRAMES`，默认 1）；UBO 预载和写入跟踪默认开（`ea91cc8`）；`PAN_G2_KBITS`；`PANVK_KBASE_WAIT_POLL` 和 latstat

涉及提交：`66276ae`（`PANVK_G2_CLEAR_MERGE`，默认关）、`cfc1487`（`PANVK_G2_PK`、`PANVK_G2_FSREQ`，默认关）、`91bde17`（写入跟踪细化、`PAN_G2_KBITS`，默认关）、`e09c4ea`（`PANVK_KBASE_WAIT_POLL`，默认关；latstat）、`ea91cc8`（`PANVK_KBASE_INFLIGHT_FRAMES`、`PAN_G2_UBO_PUSH`、`PANVK_G2_BDA_WIDEN_TRACK` 的实现和默认值改为 1；`ResetDescriptorPool` 只走在用的 set）。

构建：exp131（`66276ae` 之前）、exp132（写入跟踪细化）、exp133（= `91bde17`）、exp134（`WAIT_POLL`，latstat 被 `trace.after.s` 过滤掉）、exp135（= `e09c4ea`，latstat 不再被过滤）、exp136（按帧计的在途上限，当时是未提交的工作树）、exp137（= `ea91cc8`）。`PAN_G2_UBO_PUSH` 位 2 的改动（exp138）目前在工作树里未提交（`git status` 显示 `pan_compiler.c`、`panvk_vX_shader.c` 有改动），见 §14。

**结论（按重要性）**

1. **TOTK 的帧时间不只是 GPU 周期。** 412.8 MHz 锁频、DDR 顶档下 GPU 只忙约 62–69%。游戏线程 `Thread-9` 每帧约 25 ms CPU，其余时间在等。同一画面里，快状态只是 CPU 那边喂得更快（§5、§9）。推论：帧时间 ≈ 游戏线程 CPU 时间 + 每次同步等待的时长。这是从计数器和 profile 推出来的，没有直接测出关键路径。
2. **按帧计的在途上限（`PANVK_KBASE_INFLIGHT_FRAMES`）。** 在途数 2 时，TOTK 每次提交在 `vkQueueSubmit` 里挡 0.53–0.62 ms，一帧提交十几次。改成按帧计（上限 = n × 上一帧的提交次数）后，锁频 24.56 / 23.71 → 26.84 / 26.11 fps（`=1`，§13）；系统调频器 16.55 / 16.59 → 20.45 / 21.37 fps（+26%，原厂 22.40 / 22.18，§13）。
3. **`ea91cc8` 三项默认值。** `PANVK_KBASE_INFLIGHT_FRAMES`、`PAN_G2_UBO_PUSH`、`PANVK_G2_BDA_WIDEN_TRACK` 默认改为 1。chain151 的 TOTK 锁频结果：每三角形 `GPU_ACTIVE` 旧 32.84 / 32.61 → 新 30.28 / 30.79（−6.7%），fps 24.41 / 23.67 → 25.66 / 26.37；系统调频器 15.67 / 16.45 → 21.34 / 20.49 fps（+30%）。回退属性见 §14。本节没有记录用户对这组默认值的接受结果。
4. **对原厂的剩余差距。** 锁频下每三角形 `GPU_ACTIVE` 30.28 / 30.79 对原厂 25.0–25.1（约 1.22 倍）。§15 按计数器列出了差距的来源，那些数字是旧默认（chain149 的 d1 组）测的。

**1. 标题画面约 84 s 的暗帧不是驱动问题（chain142）**

- exp131 五轮、原厂四轮，每秒截图的文件大小在约 84 s 都有一次下跌（chain142 日志里 exp131 第 5 轮记作 `84:21`，原厂第 4 轮 `84:52`）。两种驱动都有，是标题动画。
- 这几轮帧率：exp131 26.0–26.5（每 4 s 截一次图的观察轮，不是基准），原厂 28.3–29.04。faults 0。

**2. UBO 预载（`PAN_G2_UBO_PUSH=1`）+ 写入跟踪（`PANVK_G2_BDA_WIDEN_TRACK=1`）：每三角形 GPU 成本 −2.8%，帧率没分辨出来（chain143，exp132）**

- 跟踪细化（`91bde17`）：
  - 设备记一个粘性标志 `g2_ubo_storage_seen`：建过同时带 UNIFORM 和 STORAGE / STORAGE_TEXEL 用途的 buffer。`bufwstat` 行新增 `ubobufs=<只 uniform>/stor<也带 storage>`。
  - compute dispatch 只在“可能写到被预载读取的 buffer”时才清掉已同步标志：meta 的 compute（拷贝、填充）看传输目标的用途（`g2_xfer_dst`：1 = 目标不会被预载读到，2 = 会）；普通 dispatch 看 `g2_bda_buffer_seen || g2_ubo_storage_seen`。
  - 写全局内存的片元 shader（`writes_global`）同理，只在上面两个标志之一成立时清。
  - `CmdCopyBuffer2`、`CmdFillBuffer`、`CmdUpdateBuffer` 按目标 buffer 用途（UNIFORM 或 SHADER_DEVICE_ADDRESS → 2）处理。
- TOTK 实测（诊断轮）：`bufwstat per_s widen=6082/1283 dispatch=1458 draw=8147 draw_writes=1230 ubobufs=0/stor3`。TOTK 的三个 uniform buffer 全带 storage 用途，所以每个写内存的 draw 都算：每帧约 225 次候选、约 47 次真正加宽（和 `draw_writes` 1230/s 基本相等）。细化没有把加宽降到个位数。
- `ubopush stage=4 ubo_loads=5 cand=5 promoted=5 words=11 runs=3`。
- A/B，412.8 MHz、DDR 顶档，各两轮（默认 d1 / d2 对开两个开关 t1 / t2）：

  | 每三角形 | 默认 d1 / d2 | 开 t1 / t2 |
  | --- | --- | --- |
  | fps | 24.50 / 24.51 | 24.55 / 24.38 |
  | `GPU_ACTIVE` | 32.735 / 32.929 | 31.945 / 31.903（−2.8%） |
  | `ITER_FRAG_ACTIVE` | 20.72 / 20.95 | 20.02 / 19.84 |
  | `FRAG_ACTIVE` | 255.2 / 258.0 | 245.8 / 243.2 |
  | `EXEC_ISSUE_SLOT_ANY` | 512.9 / 518.5 | 494.2 / 488.0 |
  | `ATTR_ISSUE` | 37.45 / 37.78 | 16.65 / 16.54 |
  | `LS_MEM_READ_SHORT` | 37.7 / 38.0 | 16.9 / 16.8 |
  | `CSHWIF0_WAIT_BLOCKED` | 8.26 / 7.63 | 8.30 / 7.48（没变） |
  | `MCU_ACTIVE` | 7.36 / 7.30 | 7.15 / 7.29 |

  每 1000 片元线程 `EXEC_CORE_ACTIVE` 4908 / 4935 → 4638 / 4690。
- 回归（默认配置，exp132）36 个 PASS、0 个 FAIL，faults 0。
- 没做：开着两个开关跑回归、LOR 对照、合成的“GPU 写完再读”用例。当时默认不变，之后的默认值改动见 §14。
- 注意：这组里默认轮的 `gpu_mhz` 都是 420、开关轮都是 412（约 2%，原因没查清），帧率差别在这个量级内分辨不出。结论写成“GPU 成本每三角形 −2.8%，帧率没分辨出来”，不要写成“无收益”。

**3. FAU 表和原厂的用法（离线）**

- FAU 表 128 个 word。原厂把它填满：`522a3d75`（fs-63）用 127 个，`c4c0d3cf`（fs-48）用 126 个，放不下的才留 `LD_PKA`（`c4c0d3cf` 留 47 条）。我们 fs-63 用 120 个，fs-48 只用 51 个。
- 纹理指令的 [texture, sampler] 是一个 64 位源。FAU 里没有成对的常量时，每个纹理操作要两条 MOV（`va_lower_constants.c` 只在有空余 word 的预算内配对）。fs-63 的 17 个纹理操作里 16 个是这样。
- `g2_promote_ubo_consts` 的预算是 `(FAU_WORD_COUNT - 8) * 2 - base_word`，按 handle / offset 排序选，不按使用次数。
- 指令直方图（`vulkan_fsrun` 环境，我们 / 原厂）：
  - `522a3d75`（fs-63）1073 / 643：MOV 92 / 14，LD_PKA 82 / 4，FMUL 177 / 144，LOAD 30 / 1，BRANCH 42 / 20，STORE 15 / 2。
  - `c4c0d3cf`（fs-48）1964 / 1184：MOV_IMM 145 / 42，LD_PKA 127 / 47，BRANCH 149 / 83，MOV 89 / 24，RSHIFT 90 / 32，AND 66 / 10，LSHIFT 94 / 41，U16_TO_U32 51 / 0。
- 两个 shader 都有原子加（把 `bit_count` 的结果用 `global_atomic iadd` 写进 SSBO，是游戏自己的计数器；原厂编成 `ATOM.i32`，我们是 `ATOM_RETURN.i32`），所以每帧约 45 个 draw 的 `info.writes_global` 为真。

**4. `PAN_G2_KBITS`（默认 0，`91bde17`）**

- 新 pass `pan_nir_g2_kbits`（`compiler/pan_nir_g2_kbits.c`）：沿 `ishl`、`ushr`、`iadd`、`isub`、`imul`、`iand`、`ior`、`ixor` 跟踪已知的低位（个数和值，深度 8）；32 位全已知的结果折成常量；`iadd / ior / ixor` 一个操作数已知为 0 时直接转发另一个。在 LUT3 之后跑，后面接 copy_prop / dce / cse。计入编译器 key。
- 针对的写法：Switch 翻译出来的 shader 用字节偏移 `x = (i << 6) + 720` 索引 uniform block，再算 `(min(x >> 4, 4095) << 4) + (((x >> 2) & 3) << 2)`，其中列号那一项是编译期常量。16 位乘法的拆分（`extract_u16` / `insert_u16`）来自游戏的 SPIR-V（Switch 的 XMAD），不是我们的 lowering；原厂用 `IMUL.v2u16` 加宽移位。
- 离线（主机 replay，157 个 TOTK shader）：65 310 → 64 626 条（−1.05%），7 个 shader 变了：fs-82 −188、fs-62 −117、fs-68 −105、fs-70 −96、fs-48 −74、fs-65 −52、fs-69 −52。fs-63、fs-109 不变。
- fs-48 单独的数字有两个变体（`PAN_G2_GCM_VN=4` 会打两次）：第一次 1962 → 1888，最后一次 1955 → 1837。
- 没上过平板。游戏里（§12）看不出它的单独效果，保持默认关。

**5. TOTK 的帧时间结构（本节最重要的测量）**

- 412.8 MHz 锁频、DDR 顶档下 **GPU 只忙约 62–69%**（c143 四个 6 s 窗口 `GPU_ACTIVE` 262–283 M/s；c139 四轮 65–68%）。原厂估算约 57%（估算，没有直接测）。
- 游戏主线程 `Thread-9` 两种驱动下每帧都跑约 25 ms CPU，其余时间在睡（chain144，exp133 对原厂，22.9 s / 22.5 s 窗口，观察轮）：

  | | 我们（24.75 fps） | 原厂（27.94 fps） |
  | --- | --- | --- |
  | 进程 CPU 合计 | 54.2 ms/帧（1.34 核） | 50.2 ms/帧（1.40 核） |
  | `Thread-9` CPU | 25.47 ms/帧（63% 核） | 24.44 ms/帧（68% 核） |
  | `Thread-9` 睡 | 约 13.9 ms/帧 | 约 10.3 ms/帧 |
  | 驱动库（simpleperf，8 s，cpu-clock 2000 Hz） | `libvulkan_panfrost.so` 6.48%（约 3.56 ms/帧） | `libGLES_mali.so` 4.75%（约 2.46 ms/帧） |
  | 内核 | 2.04%（约 1.12 ms/帧） | 1.45%（约 0.75 ms/帧） |
  | libc（主要是 `__memmove_aarch64_simd`） | 14.54%（memmove 13.37%） | 14.10%（memmove 12.90%） |

  原厂另有 `mali-event-hand` 1.09 ms/帧；`SDLThread` 两边都是 1.2–1.45 ms/帧。游戏的 `Thread-7` 在 vdso `__kernel_clock_gettime` 上自旋（这轮占全部样本的 18.99%）。
- 4.6 ms 的帧时间差里约 3.6 ms 是多等，约 1 ms 是 `Thread-9` 多用的 CPU。
- 游戏每帧提交约 12.5 次，全部带信号。每帧约 13.5 个 ALL_COMMANDS→HOST、MEMORY_WRITE→HOST_READ 的屏障（`10000>4000:10000>2000`），后面跟着 3–10 ms 的录制空档：游戏一帧里多次 flush 并等 GPU。
- c137 的 trace（带逐事件跟踪，录制时间被放大）：59 帧 2.211 s 的密集段，每帧 8.7 个录制段；≥300 µs 的空档每帧 16.8 ms。按“段尾事件”分：以 HOST_READ 屏障结尾、含多个 pass 和 dispatch 的段每帧 1.98 个，后面的空档平均 4.10 ms（每帧 8.13 ms）；普通屏障结尾的每帧 3.25 个、平均 0.95 ms（3.08 ms）；HOST_READ 结尾不含 dispatch 的每帧 1.05 个、1.91 ms（2.01 ms）。
- **帧率有两种状态**（chain145，exp134，412.8 MHz，同一场景，和开关无关）：p1 24.03、d1 29.75、p2 29.92、d2 29.86、p3 29.19（`fps_min` 19.8，这一轮里切回去）、d3 24.36。快状态下 6 s 窗口的 `GPU_ACTIVE` 2000 M 对慢状态 1530–1540 M（利用率约 81% 对 62%），三角形 57–61 M 对 46–47 M，每三角形 `GPU_ACTIVE` 32.6–35.1 没有系统差别。即同样的画面，快状态只是 CPU 那边喂得更快。快状态 29.8 fps 高于原厂在慢状态测到的 27.9–28.7。
- chain146 a0（慢状态）三个 CPU 簇 62–98 s 的平均频率：policy0 1375 MHz、policy4 1505 MHz、policy8 1249 MHz（上限分别是 3149、3686、4358 MHz）；governor 是 `xres`。
- 推论（见结论 1）：TOTK 在这个场景里不是纯 GPU 周期瓶颈。2.57 的“CPU 不是瓶颈”需要改写：没有线程跑满，不等于 CPU 不在关键路径上（2.57 已加更正）。以后 TOTK 的 A/B 必须同时记 CPU 簇频率，帧率只在同一状态内比较，GPU 成本看每三角形计数器。

**6. `PANVK_KBASE_WAIT_POLL`（默认 0，`e09c4ea`）和 latstat**

- 我们的 fence 等待路径：`vkWaitForFences` → `ks_wait` → `ks_wait_locked` 睡在 `ks_cond` 上；完成由事件线程 `kbase_csf_thread`（poll kbase fd、唤醒 eventfd 和最老一次提交的 KCPU fence fd）看到后跑 `done` 回调 → `pan_kmod_kbase_sync_signal_submitted` → `pthread_cond_broadcast`。两次线程唤醒串联。
- `PANVK_KBASE_WAIT_POLL=1`：等待者对 SUBMITTED、非外部、有 fd 的对象先 `poll(fd, 0)`，已完成就自己标记 SIGNALED；否则不持锁地 `poll()` 这些 fd 的 dup（最多 8 个，≤2 ms 一轮），不等事件线程转发。
- 诊断开启时每 5 s 一行 `latstat per_s waits= wait_ms= hops= hop_us= max_hop_us= evts= evt_us= max_evt_us= csfwaits= csfwait_ms= pollhits=`：睡着的 fence 等待、事件线程收到完成到等待者醒来的延迟（hop）、内核 fence 时间戳到事件线程收走的延迟（evt）、在途数限流（`pan_kmod_kbase_csf_wait`）的等待。
- exp134：带 `wait.poll=1` 回归 36 个 PASS、0 个 FAIL；TOTK 三轮对照同一状态内没有差别（29.92 对 29.75 / 29.86；24.03 对 24.36）。默认不变。
- exp134 的诊断轮（事件跟踪关）：`submitstat per_s=225–245 inside_ms=0.60–0.69 blocked_ms=0.53–0.62 between_ms=3.44–3.80 blocked_share=12–15%`，`acqstat per_s=24.2–25.7`。在途数限流每次提交挡 0.53–0.62 ms（比 2.62 记的 0.17–0.20 ms 大，那是带逐事件跟踪时测的）。
- 之前“带诊断的轮都有 26.7–27.1 fps”的现象：这次两轮诊断轮是 24.80 / 24.61，和不带诊断的一样。提交和屏障路径上的 `panvk_g2_diagnostics` 分支只做统计和日志（其余分支没逐个读）。以前那几轮偏高，推测是碰上了上面说的快状态，或者逐事件跟踪 / 截图改变了 CPU 调频状态，没有证实。

**7. 工具（gitignore 下的 `tools/work/lor-if104/`）**

- `cnt2.py label=file …`：计数器总量、每三角形、每 1000 片元线程（要在仓库根目录跑）。
- `rawdis.py <file> [offset_words] [count]`：裸 v15 二进制的反汇编。
- `replay-one.sh <outdir> <nir>… [-- ENV…]`、`replay-kb.sh`：主机 replay 单个 / 全部 shader。
- `pcg.py`、`symaddrs.sh`、`keepsym.sh`：simpleperf 调用链样本的解析和离线符号化（未剥离的库存在 WSL `/root/unstripped-<label>.so`，build id 和平板上的库一致）。
- `chain142.sh`–`chain148.sh`（后续为 chain149–153）。

**8. 更早的三个开关（提交说明里的结果，2.62 之后、本节之前做的）**

- `PANVK_G2_PK`（默认 0，`cfc1487`）：按原厂抓包里的 pixel kill 模式设 draw 和颜色预载（位 0–3）。合成用例和 TOTK（chain133–135）的线程数、`GPU_ACTIVE` 都不动，只留作测量。`earlyzs` 直方图加了 fpk 两位。
- `PANVK_G2_FSREQ` 位 0（默认 0，`cfc1487`）：片元 shader 对某个颜色附件没有输出时，该附件不再让 shader 成为必需；带颜色附件的 pass 里只清深度 / 模板的 `vkCmdClearAttachments` 不再起片元线程。平板验证没做完，默认关。
- `PANVK_G2_CLEAR_MERGE`（默认 0，`66276ae`）：pass 里第一个 draw 之前的整幅、全层 `vkCmdClearAttachments` 直接改写附件的 load 状态，不画带片元 shader 的矩形。TOTK 标题画面每帧约 12 次。exp131：回归开关两种都是 36 / 36；`vulkan_fsrun` 的 `FSRUN_CCLEAR=1|2|3` 开关前后 hash 相同。TOTK 412.8 MHz 两轮：每三角形 `FRAG_SHADER_THREADS` 50.98 / 49.02 → 48.23 / 47.04，`GPU_ACTIVE` 33.39 / 32.18 → 32.94 / 32.79（在噪声内），所以默认不开。
- `vulkan_fsrun` 新增 `FSRUN_DRAWS`、`FSRUN_DEPTH`、`FSRUN_DSCLEAR`、`FSRUN_CCLEAR`，结果行加 `zero=`；`fixtures/fsrun_slow.frag`、`fsrun_slowdisc.frag`。

**9. chain146：CPU 频率、诊断标志、ADPF；系统调频器下的实际帧率（exp134）**

- 412.8 MHz 锁频、DDR 顶档（62–98 s 的平均，CPU 三个簇 policy0 / policy4 / policy8，单位 MHz）：

  | 轮 | fps | GPU util | CPU 簇频率 |
  | --- | --- | --- | --- |
  | a0 默认 | 24.30 | 67% | 1375 / 1505 / 1249 |
  | a1 `diagnostics=1`（逐事件跟踪关） | 24.47 | 68% | 1484 / 1493 / 1200 |
  | a2 `ADPF=30` + `ADPF_THREADS=6` | 24.27 | 66% | 1608 / 1424 / 1153 |

  诊断标志和 ADPF 在 TOTK 上都没有作用。logcat 里驱动的会话建成了（`ADPF: thread … added … target 33333333 ns: ok`、`6 threads in the session: ok`）。TOTK 这个 app 自己也有一个 hint 会话（logcat：`TOTKRecompAndroid: [android] performance hint session: 10 threads (the game's busiest too): ok`）。CPU 簇上限是 3149 / 3686 / 4358 MHz，governor `xres`；policy8（两个最大核）几乎一直停在最低档 1113.6 MHz。
- **系统调频器（不锁 GPU、不锁 DDR，用户实际玩的状态）**：

  | 轮 | fps | GPU 平均频率 | GPU util | CPU 簇频率 |
  | --- | --- | --- | --- | --- |
  | g01 我们 | 20.58 | 318 MHz | 76% | 1678 / 1450 / 2208 |
  | g02 我们 | 15.99 | 332 MHz | 73% | 1852 / 1715 / 1143 |
  | g11 我们 + ADPF | 16.40 | 309 MHz | 71% | 1782 / 1549 / 1238 |
  | g12 我们 + ADPF | 16.24 | 332 MHz | 75% | 1811 / 1513 / 1204 |
  | gv1 原厂 | 22.33 | 312 MHz | 70% | 1662 / 1807 / 1114 |
  | gv2 原厂 | 21.84 | 345 MHz | 65% | 1841 / 2055 / 1173 |

  GPU 调频器把利用率维持在 75–85% 附近，频率在 238–364 MHz 之间跳（上限 1593.6 MHz）；升到 576 MHz 时利用率掉到约 47%，随即降回去。g01 比 g02 快的那一轮 policy8 有一部分时间在 2.7–3.6 GHz。
- 按 `GPU_ACTIVE = util × 帧时间 × 频率` 估：我们每帧约 13 M 周期，原厂约 10 M（1.3 倍），和每三角形的比值一致。实际游玩状态下帧率差别仍然来自 GPU 周期数，另外受 CPU 簇频率的状态影响很大。

**10. chain147：在途数 2 对 16（exp135，412.8 MHz、DDR 顶档）**

- 在途数 2（默认）：24.91 / 24.01 / 24.80 fps，GPU util 65–67%。
- `kbase.max.inflight=16`：26.62 / 26.54 / 26.51 fps（约 +8%，这个百分比只对应 `max.inflight=16`，不是按帧计的开关），GPU util 71–73%。
- 16 的诊断轮（25.99 fps）：`submitstat per_s=224–229 inside_ms=0.06–0.08 blocked_ms=0.00 between_ms=4.30–4.39`；`latstat per_s waits=90–102 wait_ms=1.84–2.05 hops=90–102 hop_us=74–96 max_hop_us=444–764 evts=54–59 evt_us=223–291 max_evt_us=3669–3906 csfwaits=0 pollhits=0`。
  - fence 等待每帧约 3.7 次、每次约 1.95 ms（每帧约 7.2 ms）。
  - 事件线程转发给等待者的延迟只有 74–96 µs，每帧合计约 0.3 ms：`WAIT_POLL` 没有可省的空间，这条线关掉。
  - 默认在途数 2 时每次提交在 `vkQueueSubmit` 里挡 0.53–0.62 ms，每帧 12.5 次提交约 7 ms：TOTK 一帧提交十几次，按“提交个数”算的上限 2 把同一帧里本来可以和 GPU 重叠的录制时间挤掉了。LOR 每帧只提交两次（2.54），上限 2 对它等于一帧。
- 由此做了 `PANVK_KBASE_INFLIGHT_FRAMES=<n>`（默认 0，exp136，未提交时的工作树）：上限 = n × 上一帧的提交次数（帧以 `QueueSignalReleaseImageANDROID` 为界），不低于 `PANVK_KBASE_MAX_INFLIGHT`，不超过 64；不 present 的程序保持原来的上限。`latstat` 行加了 `inflight_limit=`。

**11. chain148：`Thread-9` 的调用链 profile（exp135，默认配置，24.21 fps，观察轮）**

- simpleperf `-t <tid> -e cpu-clock -f 4000 --call-graph fp` 10 s，26 397 个样本（线程约 66% 时间在跑，约 27 ms/帧）。驱动的地址离线对 `/root/unstripped-exp135.so` 符号化（build id 一致）。
- 按叶子所在的库：`libmain.so` 53.8%（约 14.5 ms/帧），`libc.so` 29.3%（约 7.9 ms/帧，几乎全是游戏自己的 memmove，经过驱动的只有 0.7%），`libvulkan_panfrost.so` 12.9%（约 3.5 ms/帧），内核 3.3%。
- 经过驱动的样本合计 16.4%（约 4.4 ms/帧，含驱动调进内核的 2.4%）。按入口：`CmdDrawIndexed` 4.19%（1.13 ms/帧），`QueueSubmit2` 2.95%（0.79 ms，大半在内核的 ioctl 和 fence fd），`ResetDescriptorPool` 1.57%（0.42 ms），`CmdBeginRenderPass` 1.23%，`CmdEndRenderPass` 0.93%，`EndCommandBuffer` 0.80%（主要是 `util_flush_range_no_fence` 0.48%），`CmdPipelineBarrier2` 0.72%，pipeline bind 0.53%，`CmdClearAttachments` 0.51%。
- 自身时间最高的是 `panvk_desc_pool_free_set` 1.35%：`ResetDescriptorPool` 对 `max_sets` 个槽逐个调用。已改成只走位图里在用的 set（exp137 起，即 `ea91cc8`）。其余开销很分散，没有第二个大头。
- 结论：驱动在游戏线程上约 4.4 ms/帧（原厂的库加内核约 3.2 ms/帧），能省的在 1 ms 以内；游戏自己的 CPU（约 22 ms/帧）在 1.2–1.6 GHz 的簇频率下才是帧时间的主体。

**12. chain149：`UBO_PUSH=1` + `WIDEN_TRACK=1` + `KBITS=1` 三个一起（exp135）**

- 回归 36 个 PASS、0 个 FAIL；`vulkan_bdawrite` 三种路径（compute 写、pass 外写、默认）带 `BDA_PUSH=5` 各 2000 帧无坏帧；faults 0。
- TOTK 412.8 MHz、DDR 顶档，默认 d1 / d2 对三个开关 s1 / s2：fps 23.61 / 24.10 对 24.06 / 24.82；每三角形 `GPU_ACTIVE` 33.32 / 33.00 → 32.21 / 32.43（−2.5%），`ITER_FRAG_ACTIVE` 21.02 / 20.93 → 20.09 / 20.23，`EXEC_ISSUE_SLOT_ANY` 520.5 / 518.3 → 490.9 / 497.9，`EXEC_INSTR_CVT` 88.3 / 88.1 → 85.2 / 86.4，`ATTR_ISSUE` 37.9 / 37.7 → 16.6 / 16.7。和只开前两个（§2，−2.8%）一样，`KBITS` 在游戏里看不出来，保持默认关。
- LOR 979.2 MHz、DDR 锁定（这个场景现在 59.97–60.00 fps，到了上限）：20 s 的 `GPU_ACTIVE` 默认 5265 / 5268 M，三个开关 5279 / 5326 M（+0.3% / +1.1%）；`ATTR_ISSUE` 4974 → 4443 M（−10.7%），`EXEC_INSTR_SFU` 1875 → 2109 M（+12%，是哪个开关加的没拆），`EXEC_INSTR_CVT` +1.4%。LOR 基本持平略差。

**13. chain150：`PANVK_KBASE_INFLIGHT_FRAMES`（exp136，默认还是 0 的构建）**

- 回归不设属性 36 个 PASS、0 个 FAIL。
- TOTK 412.8 MHz、DDR 顶档：默认 24.56 / 23.71 fps（GPU util 64–66%）；`inflight.frames=1` 26.84 / 26.11（util 71–72%）；`=2` 25.86 / 26.31。`=1` 的诊断轮：`inflight_limit=9`，`blocked_ms=0.00`，fence 等待每秒 100–104 次、每次 1.84–2.14 ms。
- **TOTK 系统调频器（实际游玩状态）**：

  | 轮 | fps | GPU 平均频率 | util |
  | --- | --- | --- | --- |
  | 默认 gd1 / gd2 | 16.55 / 16.59 | 367 / 332 MHz | 71 / 73% |
  | `inflight.frames=1` gf1 / gf2 | 20.45 / 21.37 | 410 / 431 MHz | 70 / 68% |
  | 原厂 gv1 / gv2 | 22.40 / 22.18 | 332 / 329 MHz | 67 / 67% |

  +26%（16.6 → 20.9），离原厂 22.3 还差约 6%。GPU 调频器因为重叠变多把频率抬高了一档。
- LOR 979.2 MHz：默认 59.97 / 60.00，`=1` 59.99 / 59.97；诊断轮 `inflight_limit=2`、`submitstat per_s=120.0`（每帧两次提交），即 LOR 的上限没有变。

**14. exp137 = 提交 `ea91cc8`：三项默认值一起改（chain151 验证通过）**

- `PANVK_KBASE_INFLIGHT_FRAMES` 0 → 1，`PAN_G2_UBO_PUSH` 0 → 1，`PANVK_G2_BDA_WIDEN_TRACK` 0 → 1；`ResetDescriptorPool` 只走在用的 set（`~free_sets` 逐字 `ffs`，原来每次走 `max_sets` 个槽，profile 里占游戏线程 1.57%）。三项没有单独测，只测了一起。
- 回退：`debug.mesa.panvk.kbase.inflight.frames=0`、`debug.mesa.pan.g2.ubo.push=0`、`debug.mesa.panvk.g2.bda.widen.track=0`。
- UBO 预载的拷贝是命令流在 GPU 上执行到该 draw 时做的（顶点 / tiler 子队列），所以 CPU 在录制之后、提交之前改 buffer 内容没有问题；要防的只有别的子队列（片元、计算）的 GPU 写，靠屏障加宽。`g2_vt_synced` 在 `ExecuteCommands` 和查询拷贝之后清零，命令缓冲开头也是 0（保守）。
- chain151（exp137；“旧”= 同一构建用三个属性关掉）：
  - 回归不设属性 36 个 PASS、0 个 FAIL；`vulkan_bdawrite` compute 写 / pass 外写 / 默认各 2000 帧 `bad_rt1=0 bad_rt2=0`；全程 dmesg 故障 0；结束后 LOR 的库、DDR、GPU 频率范围、属性都已还原。
  - TOTK 412.8 MHz、DDR 顶档：

    | | fps | GPU util | 每三角形 `GPU_ACTIVE` | `ITER_FRAG_ACTIVE` | `ATTR_ISSUE` |
    | --- | --- | --- | --- | --- | --- |
    | 旧 o1 / o2 | 24.41 / 23.67 | 66 / 65% | 32.84 / 32.61 | 21.06 / 20.72 | 37.96 / 37.39 |
    | 新 n1 / n2 | 25.66 / 26.37 | 69 / 70% | 30.28 / 30.79 | 19.93 / 20.30 | 16.65 / 16.73 |

    每三角形 −6.7%（原厂 25.0–25.1，差距从 1.31 倍到 1.22 倍）。诊断轮 26.48 fps，`inflight_limit=8–10`，`blocked_ms=0.00`。
  - TOTK 系统调频器（DDR 不锁）：

    | | fps | 每三角形 `GPU_ACTIVE` |
    | --- | --- | --- |
    | 旧 go1 / go2 | 15.67 / 16.45 | 49.9 / 45.1 |
    | 新 gn1 / gn2 | 21.34 / 20.49 | 39.6 / 39.0 |
    | 原厂 gv1 / gv2 | 22.65 / 22.15 | 30.3 / 30.4 |

    +30%，离原厂约 7%。DDR 不锁时两边的每三角形周期都比锁频时高（原厂 25 → 30），我们相对原厂 1.29 倍。
  - LOR 979.2 MHz、DDR 锁定，四轮都是 59.99–60.00 fps（上限）：20 s 的 `GPU_ACTIVE` 旧 5252 / 5256 M，新 5324 / 5289 M（+1.4% / +0.6%）；`EXEC_INSTR_SFU` 1876 → 2114 M（+12.6%），`EXEC_INSTR_CVT` +1.7%，`EXEC_INSTR_FMA` +0.9%，`ATTR_ISSUE` −10.6%。诊断轮 `inflight_limit=2`、每秒 120 次提交，LOR 的在途上限没变；增量全部来自 UBO 预载。
- LOR 的 SFU 增量原因没找到。当时的猜想（预载以后包着 `load_ubo` 的 `if` 被 `nir_opt_peephole_select` 拍平）读代码不成立，为它加的位 2 没有提交，见 2.64 第 1 条。

**15. 和原厂逐项对计数器（每三角形；我们为旧默认 chain149 d1 组，原厂为 a412v1，同场景 412.8 MHz）**

最大的几项差别，按可能的来源分：

- **指令数**：

  | 计数器 | 我们（旧默认） | 原厂 | 备注 |
  | --- | ---: | ---: | --- |
  | `EXEC_INSTR_CVT` | 88.3 | 39.0 | 2.26 倍；多出的 55 条里 49 条是 CVT |
  | `EXEC_INSTR_FMA` | 92.5 | 81.3 | |
  | `EXEC_INSTR_SFU` | 6.97 | 4.32 | |
  | `EXEC_INSTR_NARROW` | 0.9 | 7.7 | |
  | `EXEC_ISSUE_SLOT_ANY` | 520 | 342 | 1.52 倍 |
  | `EXEC_CORE_ACTIVE` | 250 | 175 | |

- **写回**：

  | 计数器 | 我们（旧默认） | 原厂 | 备注 |
  | --- | ---: | ---: | --- |
  | `BEATS_WR_TIB` | 25.3 | 15.9 | 1.59 倍 |
  | `L2_EXT_WRITE` | 6.80 | 4.05 | |
  | `L2_EXT_W_STALL` | 5.36 | 1.65 | |
  | `L2_WR_MSG_IN_STALL` | 5.29 | 0.155 | |
  | `FRAG_TRANS_ELIM` | 0 | 0.058 | 原厂的 `FRAG_PTILES` 0.237，约 24% 的 tile 被 transaction elimination 跳过 |

- **load/store**：

  | 计数器 | 我们（旧默认） | 原厂 | 备注 |
  | --- | ---: | ---: | --- |
  | `BEATS_RD_LSC` | 10.3 | 3.67 | |
  | `BEATS_WR_LSC` | 10.4 | 3.30 | |
  | `LS_MEM_READ_FULL` | 3.29 | 0.225 | |
  | `LS_MEM_WRITE_FULL` | 3.40 | 0.705 | |
  | `LS_MEM_READ_SHORT` | 38.2 | 5.5 | 开 UBO 预载后 16.9 |
  | `ATTR_ISSUE` | 37.9 | 3.59 | 开 UBO 预载后 16.6 |
  | `L2_RD_MSG_IN_CU` | 1.79 | 0.015 | |
  | `L2_SNP_MSG_IN` | 1.87 | 0.096 | |

- **原厂有 pre-pass / HSR buffer，我们没有**：

  | 计数器 | 我们（旧默认） | 原厂 |
  | --- | ---: | ---: |
  | `FRAG_PRIMITIVES_OUT_PRE_PASS` | 0 | 0.165 |
  | `FRAG_WARPS_PRE_PASS` | 0 | 0.40 |
  | `FRAG_QUADS_HSR_BUF_EZS_UPDATE` | 0 | 6.5 |
  | `FRAG_MAIN_PASS_STALLED_BY_PRE_…` | 0 | 14.6 |

  `FRAG_SHADER_THREADS` 50.7 对 44.8（1.13 倍）。

- **纹理**：`TEX_CFCH_NUM_DIRECT_PATH_OPERA…` 2.41 对 0.08（R32F 没用 AFBC；2.46 的 `PAN_G2_AFBC_R32` 对应这一项），`BEATS_RD_TEX_EXT` 25.9 对 20.9。
- **tiler**：`ITER_TILER_ACTIVE` 4.97 对 3.36，`TILER_ACTIVE` 3.72 对 3.19，`PRIMASSY_POS_SHADER_WAIT` 2.41 对 1.94。
- **CVT 的一个来源**（`fs-48`，`c4c0d3cf`）：我们每个 `textureSize()` 是 `LD_PKA.i64` 读描述符 + `ICMP.v2u16` + `BRANCH` + 两条 `U16_TO_U32` + 两条 `IADD_IMM` + `BRANCH` + 两条 `MOV_IMM`，后面再 `S32_TO_F32`、`FMUL`、`FRCP`；原厂直接从 FAU 读浮点尺寸和算好的倒数（`FMA r3 <- r1, u48, u218; FROUND; FADD u217; FMUL r5 <- r3, u42`）。`fs-48` 里 `U16_TO_U32` 51 条，约 25 处。`PAN_G2_TEX_SIZE_FAU`（默认 0，2.45 给 LOR 做的）能去掉读描述符那一段。chain152 后续在 TOTK 逐项实测，结果见 2.66。

**未解决、需要注意（2026-12-12）**

- **2.60 的黑背景截图**：`PAN_G2_UBO_PUSH=1` 带加宽的一张截图背景全黑（2.60），当时没有复现。本节第 1 条给了解释：标题动画在约 84 s 有一次暗帧，原厂驱动同样有；2.60 的 `chain124` 里默认配置也截到过接近全黑的一张。所以这张截图不算 `UBO_PUSH` 的问题。默认开的依据是：回归 36 个 PASS、`vulkan_bdawrite` 三种路径各 2000 帧无坏帧、TOTK 和 LOR 各十几轮无故障。**没有覆盖到的**：没有“同一个 pass 里 GPU 先写 UBO 再读”的合成用例，secondary command buffer 只靠保守清零（`g2_vt_synced`）。画面出问题时先设 `debug.mesa.pan.g2.ubo.push=0` 对照。
- **默认值的接受**：`ea91cc8` 的三项默认值是按测量结果自行决定的，用户还没有在游戏里验收。
- **`PANVK_KBASE_INFLIGHT_FRAMES`** 对 LOR 的影响只测到上限（`inflight_limit=2`，`submitstat per_s=120.0`），没有 LOR 上的 fps 差别。
- **`gpu_mhz`**：§2 的默认轮是 420、开关轮是 412，原因没查清。
- **`PAN_G2_KBITS`** 的 TOTK 单独效果没测，组合里看不出（§12）。
- **SFU 增量**：chain153 只完成回归，原猜想经读代码排除，实际来源待定位（2.64）。

### 2.64 2026-12-12 `PANVK_G2_IRD` 位 4 读到旧数据（默认改回 11，位 5 修好）；30 s 计数器窗口；tile 写回差在哪；`UNUSED_ATT`、`FBD_WRITE`、`AFBC_YTR`

逐轮数字在 `tools/work/handoff-2.63-facts.md` §19–§27（本地，不进仓库）。TOTK 都是标题画面，412.8 MHz；“DDR 2750”是把 DDR 压在系统调频器实际常待的 2750 MHz。

1. **`PAN_G2_UBO_PUSH` 位 2 撤掉**（chain153 只跑了回归）。之前说的 peephole select 推测不成立，LOR 上 SFU 增加的原因未知。
2. **计数器窗口**：80–86 s 的 6 s 窗口每轮落在标题动画不同位置，单轮差 ±3–4% 分不出来。`tools/device/totkab2.sh` 从 62 s 起连取五次（约 30 s），`work/lor-if104/cntmerge.py` 合并，重复性约 0.5%（基线 41.78 / 41.56、41.76 / 41.83）。之前用 6 s 窗口得出的“跳过深度预载 −4.1%”“`AFBC_R32=7` −4% 到 −6%”都偏大。
3. **DDR 档位**：系统调频下 DDR 在 1672–4200 MHz 之间（62–98 s 每秒采样，从不到 9600）。DDR 2750 时每三角形 `GPU_ACTIVE` 我们 41.8、原厂 30.6–30.9，**约 1.35 倍**（顶档 1.21 倍）。差在写：`L2_WR_MSG_IN_STALL` 23 对 4.8，`L2_EXT_WRITE_BEATS` 13.9 对 8.0，`BEATS_WR_TIB` 25.9 对 15.6。
4. **tile 写回不是这些原因**（都实测排除）：transaction elimination（交换链一个 tile 都消不掉，AFBC 目标消掉的不减写拍数）；多余的深度写回（`UNUSED_ATT` 位 0 没效果，硬件本来不写没改过的深度 tile）；写使能放在 RT 还是帧描述符、RT dithering（`FBD_WRITE` 1 / 3 / 4 都不变）；LS 溢出写（不到外部内存）；`LINK_VARY`（DVS 已占可见图元约 95%）。**更正**：深度 D32F 是 AFBC（`…341`），不是 2.63 里说的没有 AFBC。
5. **合成写回量**（`vulkan_unatt` 1024×1024，`UNATT_BENCH`，每个处理过的 tile）：噪声内容各格式我们和原厂一样；渐变内容 RGBA8 持平（128.7 对 131.2），**B10G11R11 我们多 20%**（139.4 对 115.8）。TOTK 的 800×448 B10G11R11 目标我们带 YTR（修饰符 `…351`），新开关 `PAN_G2_AFBC_YTR` 去掉 YTR 来验证，还没测。RGBA16F 两张颜色时原厂 tile 是我们的两倍大，按像素算写回量一样。
6. **`PANVK_G2_IRD` 位 4 会读到旧数据**（exp128 起所有默认构建）。`vulkan_unatt`（第二个 pass 写完后拷出检查）在另有 8 个进程渲染时，`IRD=27` 每轮都读回第一个 pass 的整块（16×16）旧值；`IRD=11 / 3 / 1 / 0`、exp120、原厂都是 0 失败；空闲时约十轮一次。`BARRIER_SB=0`、`INV_BY_STAGE=0` 不影响。根因：位 4 放宽有等待者的屏障时把源队列的读缓存失效（`others = invalidate`）也去掉了，只有等待者是片元任务时才成立（`RUN_FRAGMENT` 自带失效）；计算队列的拷贝从纹理缓存读到预载留下的旧块。
   - `5a52008` 把默认值改回 11：负载下 40 轮 0 失败，回归 36 / 0，TOTK 41.76 / 41.83 对 `ird=27` 41.72 / 41.92（持平），**LOR 每帧 `GPU_ACTIVE` +4.5%**（15.32 对 14.63，三轮）。
   - `08eab0e` 加位 5（`IRD=59`）：失效保留，`FLUSH_CACHE2` 推迟到片元迭代器之后，信号和令牌再推迟到它之后，片元队列仍不排空。负载下 48 轮 0 失败，对照 `ird=27` 7/8 失败。**默认值仍是 11**；`ird=59` 的回归、TOTK、LOR 测速（chain167）收工时中断，没有结果。
   - LOR 槽里现在还是 exp128（带这个问题）。
7. **新开关（都默认关）**：`PANVK_G2_UNUSED_ATT`（pass 结束时去掉没人用的附件的预载 / 写回；位 3 在 `08eab0e` 修正前不会触发；`vulkan_unatt` 里位 2 不触发是因为那两张图带 CRC 表）、`PANVK_G2_FBD_WRITE`、`PAN_G2_AFBC_YTR`、`PANVK_G2_IRD` 位 5。`UNUSED_ATT=7` 在 TOTK 上 −0.7%，噪声边上。
8. **`AFBC_R32=7`**（30 s 窗口，DDR 2750）：40.74 / 41.14 对 41.79，−2%，纹理外部读 26.3 → 23.4。截图大小正常，画面没看。
9. **回归的覆盖**：回归是单进程、空闲 GPU，看不到第 6 条；回归的 5045 个 pass 也一个都没被 `UNUSED_ATT` 抓到。改屏障或附件写回的开关要加 `vulkan_unatt`（多进程负载）一起验证。

### 2.65 2026-12-12 Turnip 对照与 O3 的 CPU 拷贝路径

- **用户报告**：骁龙 8 Gen 3 上 Turnip 跑 TOTK 达到 1080p / 60 fps，同机高通原厂达不到。还需确认内部渲染分辨率、输出分辨率、LSFG 是否开启、真实渲染帧率和存档场景。**上游源码注释**另记 Adreno 750 以 720p 跑空岛，GPU heap 关约 15 fps，开后 27.6–30 fps，GPU 33 → 16 ms。这两条记录的测试条件不同，O3 现有数据主要来自标题或过场。[TOTKDroid `device.c:2164`](https://github.com/mamcjr/TOTKDroid/blob/727915858666f3381a2cc244c5b077a0de4b86e9/runtime/nvn/vulkan/device.c#L2164-L2169)
- **O3 实际路径**：TOTKDroid 0.5.3-beta 的原厂日志 `tools/work/totk/vendor-1.log:25,38` 显示扩展可用、应用策略跳过 host import，shader global memory 走 CPU copies。PanVK test74 的 `tools/work/totk/test74-1.log:40,84` 也确认 CPU copies。两边都已启用渲染目标就地读取（原厂 `:470`、test74 `:473`）和异步命令翻译（`:155`、`:158`）。两份日志均只保存在本地。
- **两种 heap 路径**：本地上游参考 `references/totkdroid` 固定于 `7279158`。Host import 把已有 guest 指针导入 Vulkan；上游自动策略排除 G2-Ultra，并记录了 host import 加 global-memory arena 时菜单文字丢失。Placed map 则把 Vulkan 分配的内存映射到 guest 地址，test74 上报 placed maps 可用、host import 不可用。O3 之前的 `MEMFD=1` 试验中，非缓存导出内存的原子访问触发 `SIGBUS`，缓存 system heap 路径遇到一致性问题（2.4）。约 34 MiB/帧来自 `stat_upload_bytes` 的上传区间申请量，实际拷贝字节数和耗时待量。[Host import 策略 `device.c:573`](https://github.com/mamcjr/TOTKDroid/blob/727915858666f3381a2cc244c5b077a0de4b86e9/runtime/nvn/vulkan/device.c#L573-L605) · [Placed map `exec.c:7285`](https://github.com/mamcjr/TOTKDroid/blob/727915858666f3381a2cc244c5b077a0de4b86e9/runtime/nvn/vulkan/exec.c#L7270-L7294)
- **优先量等待和搬运**：应用有条件地从 heap 直接绑定顶点和索引，回退时走拷贝。`CMD_COPY_BUFFER_TO_BUFFER` 的 CPU 回退会 `renderer_flush()`。上游曾记录每帧仅 304 字节的 compute 结果拷贝带来约 2.7 ms 的等待，原因是等前序 GPU 工作完成。这是上游个案，O3 需定位是否命中同一调用点并量关键路径。本次只复核源码和现有日志。[`exec.c:9051` 直接绑定](https://github.com/mamcjr/TOTKDroid/blob/727915858666f3381a2cc244c5b077a0de4b86e9/runtime/nvn/vulkan/exec.c#L9051-L9069) · [`exec.c:6599` GPU 拷贝](https://github.com/mamcjr/TOTKDroid/blob/727915858666f3381a2cc244c5b077a0de4b86e9/runtime/nvn/vulkan/exec.c#L6599-L6616) · [`exec.c:12407` CPU 回退](https://github.com/mamcjr/TOTKDroid/blob/727915858666f3381a2cc244c5b077a0de4b86e9/runtime/nvn/vulkan/exec.c#L12407-L12427)

### 2.66 2026-12-12 TOTK 离线复核：RT0 写回和交换链清屏

- 本地 `tools/work/lor-if104/sgtotk/c137/events.txt` 以 `3408x2272` 交换链 `LOAD` 划出 62 个完整帧间隔。`B10G11R11` RT0 的 `1920x1080` / `1600x896` 每帧分别有 **11.89 / 7.39 次 STORE**，相邻 pass 按截断图像 ID 匹配到 **3.89 / 1.39 对 STORE→LOAD**。前一组共 241 对，伴随写入到采样读的屏障，不能直接合并。截断 ID 和 pass 计数只能给出候选的逻辑上限，实际 tile 写拍数和 GPU 时间仍需测量。
- `events.txt:2217` 起，交换链零 draw `CLEAR` 后跑三个后处理 pass，再 `LOAD` 同一目标。应用层可先确认中途没有读交换链，再试把清屏延后到最后一段，同时保留黑边，核对完整画面和写回计数。此次未改代码或上机。
- chain152 已完结（本地 `tools/work/handoff-2.63-facts.md` §16，exp137、412.8 MHz、DDR 顶档）。前四项合开 CVT −23%，`GPU_ACTIVE` 仅约 −1.5%，接近轮间波动，降低 CVT 暂不优先。`AFBC_R32=7` 顶档周期持平，DDR 2750 的 30 s 窗口已测约 −2%（2.64 第 8 条）。

### 2.67 2026-12-13 IRD 默认 59；交换链清屏延后（`PANVK_G2_EMPTY_CLEAR`，默认 2）

提交 `1bf9bde`（IRD）、`b317e2a` / `1259ad0` / `9b757c3`（清屏）。完整数字在本地 `tools/work/handoff-2.63-facts.md` §28、§29。

1. **`PANVK_G2_IRD` 默认 59**（exp147，chain167 / 168）。回归 36/0；`vulkan_unatt` 在另 8 个进程渲染时模式 0–4 各 0/8 失败（对照 `IRD=27` 模式 4 3/4 失败）。LOR 979.2 MHz、锁 DDR 每帧 `GPU_ACTIVE`：`IRD=11` 15.24 / 15.31 M，59 为 14.70 / 14.56 M（−4%）。TOTK 持平（41.37 / 41.68 对 41.22 / 41.51）。
2. **`PAN_G2_AFBC_YTR`**（默认 0）：合成测试里 B10G11R11 每 tile 写回 72.4 → 57.6 拍（原厂 57.9），外部写 36.3 → 28.9（原厂 28.8）。TOTK 只影响 800×448 及更小的目标，`GPU_ACTIVE` 在噪声内，保持关。
3. **TOTK 的交换链清屏**：每帧先跑一个零 draw 的 CLEAR + STORE pass 清 3408×2272 线性交换链（usage `0x15`），中间三个 1920×1080 pass，再 LOAD 同一张图画 2 个 draw。位 1 不跑清屏 pass，把后面的 LOAD 改成 CLEAR，黑边照样清出来。
4. **实现要点**：清屏和 LOAD 都要在 `COLOR_ATTACHMENT_OPTIMAL` / `ATTACHMENT_OPTIMAL` 布局，这时只有颜色附件能访问这张图。别的布局的图像屏障、resolve 到它、局部 render area、`ExecuteCommands`、`EndCommandBuffer` 都会先补发真正的清屏。零 draw pass 结束时 `fb->sample_count` 还没定，要看 `r->fb.nr_samples`（exp149 因此在 TOTK 从不触发，exp152 修好）。
5. **正确性**：`vulkan_unatt` 加了模式 5–8（清屏后 图像屏障拷出 / 结束命令缓冲再拷出 / 局部 LOAD / 整图 LOAD）。chain171：`empty.clear=6`（位 1 加测试位）、默认、原厂全部 0 错；诊断确认模式 8 走转换、模式 5 走补发。TOTK 每帧的清屏 pass 全部转换（57 次），0 次补发。chain173（exp153 默认值）：回归 36/0，8 进程负载下模式 0–8 各 0/4 失败，0 个 GPU fault；但测试图不是交换链，默认值 2 在这里不触发。chain176 在 8 进程负载下用 `empty.clear=6` 重跑：模式 0–8 各 0/4 失败，诊断计到 80 次 drop、20 次 convert（模式 8）、60 次 flush（模式 5–7）。
6. **TOTK 收益**（chain172，412.8 MHz、DDR 2750、30 s 窗口，每三角形）：`GPU_ACTIVE` 41.45 / 41.44 → 38.48 / 39.07（−6.4%），原厂 30.88 / 30.50，从 1.35 倍到 1.27 倍。写侧 L2 停顿 23.2 → 14.4（原厂 4.8），外部写 13.8 → 11.5（原厂 7.9）。fps 21.9 / 21.6 → 22.7 / 23.6（原厂 24.3 / 25.2）。截图正常。
7. **LOR**：没有这种 pass，每帧 `GPU_ACTIVE` 14.64 / 14.58 对 14.60 / 14.62 M，画面正常。
8. **剩下的写回差距**：按写出的 tile（`FRAG_PTILES − FRAG_TRANS_ELIM`）算，去掉清屏后每 tile 的 `BEATS_WR_TIB` 和原厂持平（88 拍）。原厂每三角形 0.06 个 tile 被 transaction elimination 跳过（约四分之一），我们是 0。去掉清屏后外部写少了约 2.9，只是 5.9 差距的一半；之前“差距正好一张交换链”的说法不对。
9. **LOR 驱动槽换成 exp153**（chain173）：exp128（有 2.64 的旧数据问题）备份为 `lor-exp128.so`，`lor-orig.so` 同步为 exp153。
10. 平板上 `dmesg` 的 `Process delayed fence … timeout` 来自壁纸应用 `io.wallpaperengine.weclient` 的 GL 线程，在 8 进程负载下等 fence 超过 1 s，不是驱动错误；链脚本的 `faults()` 已排除。

### 2.68 2026-12-13 交换链 CRC 默认开（`PANVK_G2_ANB_CRC=1`）；TE、memory group、varying 写都不是剩下的差距

完整数字在本地 `tools/work/handoff-2.63-facts.md` §29.2。均为 TOTK 标题场景、412.8 MHz、DDR 2750、每三角形。

1. **transaction elimination**：原厂每帧跳过约 2.05 万个 tile。我们默认 0，`ANB_CRC=1` 约 530，再加 `AFBC_CRC=1` + `CRC_INTERSECT=1` 约 8.6 千，`CRC_BPP=8` 不再增加。`empty.clear=0` 时交换链 CRC 跳过 0 个，所以不是清屏延后挡住了 TE。TOTK 最后一个 pass 让交换链几乎每个 tile 每帧都变，交换链 TE 空间很小。
2. **`PANVK_G2_ANB_CRC` 默认改 1**（exp154）：8 轮同场对照每轮都低，`GPU_ACTIVE` 平均 −1.6%，`L2_WR_MSG_IN_STALL` 14.4 → 12.5。LOR 的交换链带 STORAGE，不受影响。chain179：回归 36/0，TOTK 默认跳过 tile 0.002（开关生效），画面正常；exp154 装进 LOR 槽（exp153 备份为 `lor-exp153.so`），LOR 画面正常、60 fps。
3. **全目标 CRC**（`AFBC_CRC` + `CRC_INTERSECT`）：−1.5% 左右，在轮间波动内，保持关。画面正常。
4. **`PANVK_G2_IMPORT_GROUP=10`**（导入的 dma-buf 进 group 10）：两轮都没有变化，不是交换链写停顿的原因。
5. **`PANVK_G2_VARY_NOFS=1`、`PAN_G2_LINK_VARY=1`**：回归 36/0，TOTK 所有 LS 计数器都不变，不是 varying 写。
6. **剩下的差距在 load/store 单元**：每三角形 `LS_MEM_READ_FULL` 3.35 对 0.18、`LS_MEM_READ_SHORT` 16.1 对 4.65、`LS_MEM_WRITE_FULL` 3.43 对 0.645、`L2_SNP_MSG_IN` 1.94 对 0.098、`L2_RD_MSG_IN_CU` 1.86 对 0.015、`COMPUTE_ACTIVE` 38.4 对 29.3。来源还没找到；`tools/work/astra3/` 有一份 codex 只读分析（结论未验证）。
7. 写停顿和清屏的关系：`empty.clear=0` 时清屏 pass 多 8.8 的写停顿，外部写只多 2.3，线性交换链写每拍的停顿远高于别的写。

