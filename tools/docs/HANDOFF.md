# Mali-G2 驱动开发交接

接手先读本文件和根目录的 [AGENTS.md](../../AGENTS.md)、[driver/AGENTS.md](../../driver/AGENTS.md)。本文件只写当前状态、约束和下一步，**改写而不是追加**；实验过程和数字写进实验记录（见“文档放置”）。更早的原文在 [archive/HANDOFF-2026-12-19.md](archive/HANDOFF-2026-12-19.md) 和 [archive/HANDOFF-2026-12-14.md](archive/HANDOFF-2026-12-14.md)。

Policy marker: biblioklept

## 1. 现状（2026-12-21）

**目标**：XRing O3 的 Mali-G2-Ultra-NX（Valhall v15）上，TOTK 达到原厂驱动的 150%–200%（用户 2026-12-19 定的；之前是追平）。世界里已远超这个目标，用户 2026-12-20 提出之后只专注优化我们自己的驱动：TOTK 的速度不再和原厂比，只和自己的上一版比，看绝对帧率和每帧耗时。原厂驱动只用来核对画面和指令编码，以及给 TOTK 以外的游戏做对照。主测 TOTK（TOTKDroid 重编译版 `com.totkrecompandroid`），兼顾 LOR（`io.github.freefrank.lostodyssey`）。只改驱动。

**现在的目标（2026-12-21 起）**：持续优化性能，并让优化覆盖大部分游戏（用户的 `/goal`），见下一步第 3 项。之前的目标是 LOR 1080p 120 fps（下一步第 1 项）：系统把 LOR 的 GPU 限在 979.2 MHz，关掉泛光、抗锯齿，阴影图 1 倍、各向异性 4 倍，再加 `VT_TRACK=162` 和 `K=1`，系统调频下能稳在 120 fps，只维持到小米过热限帧（约 40 s）（2.70 §10–§12）。

| 条件 | 我们 | 原厂 | 出处 |
| --- | --- | --- | --- |
| **TOTK，进游戏后（山洞，站着不动），系统调频** | **60.00 fps**（应用的上限，最低 60.00） | 7.31 fps | 2.69 §133 |
| TOTK，进游戏后，右摇杆一直转视角，系统调频 | **60.00 fps**（应用的上限，最低 59.5） | 11.6 fps（3.8–23.4） | 2.69 §134 |
| 同上，去掉应用的帧率上限（最高 120） | **110.9 fps** | 12.6 fps | 2.69 §134 |
| TOTK 户外，监视堡，站着不动，系统调频 | **49.58 fps**（exp293，不补帧、不限帧，两轮平均；GPU 受限）；2.69 §138 时 30.69 | 2.24 fps | 2.70 §33、§35；2.69 §138 |
| TOTK 户外，卡卡利科村 / 海拉鲁平原 / 第一座空岛，同上 | **46.45**（exp293，同上）/ 59.88 / 60.00 fps | 3.06 / 3.27 / 4.57 fps | 2.70 §35；2.69 §138 |
| 站着不动，主机内存导入关掉（应用的拷贝模式） | 7.23 fps | 7.31 fps | 2.69 §133 |
| TOTK，进游戏后，去掉应用的帧率上限（最高 120） | **104.4 fps** | 9.10 fps | 2.69 §133 |
| TOTK，标题场景，系统调频，应用默认设置（剧情锁 30） | 30.20 fps（上限） | 23.37 fps | 2.69 §133 |
| 同上，去掉剧情的 30 fps 限制（只用来测余量，动画会快放） | 60.00 fps（上限） | 22.47 fps | 2.69 §133 |
| TOTK 标题，拷贝模式，GPU 锁 238.74 MHz、DDR 2750（GPU 受限） | 19.95 fps（exp236），每三角形 `GPU_ACTIVE` 26.48 | 20.92 fps，25.34（同日） | 2.69 §132 |
| **LOR 1080p（16:9 窗口、缓冲 60%、AO 关），系统调频** | 107–110 fps（`VT_TRACK` 默认 2；慢的启动只有 70–90）；GPU 被系统限在 979.2 MHz、一直满载 | — | 2.70 §1、§2、§10 |
| **同上，再关泛光、抗锯齿、动态阴影，阴影 1 倍，各向异性 4 倍** | **120 fps**（两轮 119.2 / 119.3，第 12 s 起到过热限帧前一直 119–120） | — | 2.70 §10 |
| **同上但保留动态阴影，加 `VT_TRACK=162`** | **120 fps**（正常启动第 12–44 s；不带 `K=1` 只有 113–115） | — | 2.70 §11、§12 |
| 同上，GPU 锁 1593.6 MHz | **120 fps** 稳定，约 33 s 后过热限到 60 | — | 2.70 §1 |
| LOR，979.2 MHz、DDR 最高档 | 61.1 fps，每三角形 `GPU_ACTIVE` 比原厂少 2.9%（exp221） | 61.0 fps | 2.69 §129、§134。约 61 fps 是小米系统的限帧，不是 GPU 的极限 |

**收益从哪来**：TOTK 进游戏后的瓶颈是应用的渲染线程用 CPU 在客体堆和 GPU 之间来回拷贝（约占该线程 85% 的时间），两个驱动一样慢。驱动提供 `VK_EXT_external_memory_host` 后，应用直接把 2144 MB 的客体堆导入 GPU，拷贝就没有了。原厂 r56p0 列出了这个扩展，但没有可用的内存类型，导入必定失败，所以原厂只能走拷贝。默认的 60 fps 是应用设置的上限。导入模式的画面比拷贝模式完整：拷贝模式在两个驱动上都少了环境光（§133）。

**驱动自己补帧**（`PANVK_G2_FRAMEGEN=3`，默认关，§134）：驱动在 present 时用运动搜索生成中间帧，对所有用这个驱动的应用有效，屏幕要在 120 Hz。TOTK 世界里游戏保持 60.00 fps，屏幕每秒显示 120 帧；30 fps 的剧情补到 60。代价是整机多耗约 1.7 W（约 23%）和多一点延迟（没有测）。小米的系统对 LOR 限 60 帧（`/data/system/mcd/df`，游戏加速写的），生成的帧也算数，驱动发现被限就自动暂停、隔 5 到 80 秒重试一次；LOR 上开着没有好处（限制撤掉的几秒里它自己的帧还会降到约 47），不要给它开。代码：`panvk_g2_framegen.c`（接管加载器）、`panvk_g2_interp.c` 和 `framegen/*`（插帧）。模式 5 用用户自己的 `Lossless.dll`（LSFG），只在带 `-Dpanvk-g2-lsfg=true` 的构建里有，代码在 GPL 文件夹 `lsfg/` 和 `panvk_g2_lsfg.c`（2.70 §17）。驱动启动时会读应用目录下的 `panvk.conf`（KNOBS 有说明）。

**TOTK 世界里的画面 glitch**（§135）：原厂有的黑方块和光照闪烁来自应用的拷贝模式，内存导入下没有。导入模式剩两种：某个物体缺一帧，是应用跳过还没载入完的着色器，驱动不修，用户可以在应用里开“等待着色器”，代价是第一次见到的着色器会卡住；切镜头后人物火光闪一帧，是 GPU 读到 CPU 缓存还没写回的旧 uniform，exp252 已修（`PANVK_G2_IMPORT_CLEAN`，默认开）。这个修法只管 uniform；导入内存里的顶点、索引、SSBO 仍由应用自己清缓存，没有专门测过。

**按应用的开关**：TOTKDroid 按设备名对所有 Mali-G2-Ultra 关掉了导入，所以驱动识别到进程名是 `com.totkrecompandroid`（且 v15、内存不少于 7 GB）时，默认 `PANVK_G2_HOST_IMPORT=3`，并替应用设 `LARECOMP_VK_HOST_IMPORT=1`。要关掉：在应用的 Driver variables 里写 `PANVK_G2_HOST_IMPORT=0`。在 0.5.3-beta 上实测；0.5.8-beta 只看过代码。

**GPU 侧的差距**（拷贝模式、锁频的对照，没有因为上面的改动而变）：系统调频和 412.8 MHz 下帧率持平，238.74 MHz 下慢 4.6%；同频下每三角形 `GPU_ACTIVE` 多 4.5%（238.74 MHz）和 3.5%（412.8 MHz），exp221 时是 8.9% 和 7.5%。片元迭代器时间持平（+0.4%），tiler 迭代器多 55%（其中空转约占六成）。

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

**驱动**：HEAD 见 `git log -- driver`，默认值见 [KNOBS.md](KNOBS.md)。最近的默认改动：exp185 的四项编译器默认（2.69 §63），`PAN_G2_MEDIUMP=1`（§73），`PAN_G2_ISEL` 加位 19 = 655615（exp192，§78），exp209 的五项（`FINISH_NOFLUSH`、`PROMO_REUSE`、`IDVS_STORE_POS`、`UBO_PUSH=23`、`PAN_G2_ISEL=3899647`，§108、§109，每三角形 `GPU_ACTIVE` −1.5 到 −1.9%），exp221 的 varying 打包加长顶点 shader 提前着色（`PAN_G2_LINK_VARY=2`、`PANVK_G2_EARLY_VS=8192`，§125、§126，每三角形 `GPU_ACTIVE` TOTK −2.0%、LOR −4.0%），exp236 的 `PANVK_G2_VT_TRACK=2`（顶点队列只在碰到前面写过的内存时才等，§132，TOTK 238.74 MHz 每三角形 −4.1%、+7.6% fps，LOR 不变）；exp301 起 `VT_TRACK` 对所有应用都是 226，不再按包名取（2.70 §45）；exp302 编译器两处提速、输出逐字节不变，TOTK 最慢的着色器主机上 6.7 → 0.6 s、平板上 decal 建管线 2.9 → 1.8 s（§46）。按包名取默认值的只剩 TOTKDroid 的录制线程、驱动补帧和客体堆导入。

**平板上的驱动**：`drv/` 下每个 18 MB；最新是 exp302（`6a29c8752f5c0ca6106b942c0be05341`，exp301 加编译提速，回归 44 项全过，2.70 §46）和 exp301（`3394dada3e593781c13411445de924b9`，`VT_TRACK` 所有应用 226，回归 44 项、`astccheck` 120 例全过，§45），都还没有装进任何槽；当前推荐 exp295（`b77943d819494e31c0279863c58d16c4`，带 LSFG，exp293 加渲染线程少两处原子操作和计算队列拷贝的写入范围，回归 44 项全过，2.70 §38）；exp293（`049b0f1a169748657a11bf39a98a9eb4`，exp292 加 TOTKDroid 进程里 `VT_TRACK` 默认 226，2.70 §35）；exp292（`5d7b25288238a7202c7406c1ffe90d49`，2.70 §32 回归 44 项全过）；exp220 会让 LOR 崩，不要用。LOR 驱动槽没有换成新驱动，槽里的库以 `/data/local/tmp/mali-g2/lor-orig.so` 为准。TOTKDroid 的驱动槽（应用外部目录 `files/drivers`，只放一个包）2026-12-20 先换成 exp253，后换成 exp259（2.69 §140），2026-12-21 先换成 exp292（2.70 §32），当晚换成 exp295（用户让我自己决定；应用自己的加载方式核对过，山洞 60.0 fps，2.70 §41）。exp295 在 TOTKDroid 里默认 `VT_TRACK=226`、驱动补帧（模式 3）和录制线程；用户在 G2 补帧 APP 里把补帧设成“关”就能关掉补帧。平板 `drv/` 里有 exp282（`595e6f7d749ad6f750d35fb12a32b1e9`，2.70 的测试都用它）和 exp283（`f27ca3e28c3eee87c1bda96d19484aaa`，exp282 加 LOR 进程里 `VT_TRACK` 默认 162，还没有不加属性实测）、exp284、exp285、exp287、exp288（带 LSFG 的构建，2.70 §17、§20、§21），以及 exp289、exp290、exp291 和 exp292（浮层、限帧等，2.70 §22–§31；exp292 只修了版本号），以前的包在 `/storage/emulated/0/mali-g2-sync/drv/`（`exp259.zip`、`exp253.zip`、`exp252.zip`、`exp250.zip`），用 `tools/device/totkslot.sh` 换回；用户最早的包在 `/data/local/tmp/mali-g2/totk-driver-before`。Eden（`com.miHoYo.Yuanshen.nightly`）的驱动槽在卡比测试期间是 exp31x，测完要换回用户原来的 `test62`（库 md5 `dba5ef1e5fbd24d0e24c5fb3c9b27d89`，见下一步第 3 项）。测试前的备份每次重建：`edeninst.sh` 只在没有 `eden-before` 时备份，旧的要先挪走（chain424 结束时改名为 `eden-before-c424`）。LOR 现在选的是系统驱动（用户 12-21 14:44 自己改的），chain391 会因驱动槽对不上而停下，不要替用户改回。TOTK 的测试存档（`slot_00`）留底在 `/data/local/tmp/mali-g2/totk-save-1219`。

## 2. 下一步

0. **G2 补帧 APP 和驱动在游戏里的设置（用户 2026-12-20 的想法，2.70 §16–§31）**。已做：
   - 补帧模式 5：带 LSFG 的构建（`BUILD_ENV="LSFG=1"`，GPL）用用户自己的 `Lossless.dll` 里的着色器生成中间帧。TOTK 监视堡 3408×2272、1593.6 MHz，原地读每生成一帧 3.26 ms（运动搜索 25%）/ 4.07 ms（50%）；模式 3 是 1.89 ms。同一条链里比显示帧率，模式 3 是 90.1，模式 5（拷贝进，50%）是 75.1（chain400）。驱动补帧插的是最终画面，含界面。
   - APP「G2 补帧」0.3（`tools/g2fg-app/`），补帧和其他驱动设置不用 root：APP 和游戏都要「所有文件访问」（TOTKDroid、LOR 有，Eden 没有）。APP 把 DLL、`<包名>.conf` 和 `all.conf` 写进 `/storage/emulated/0/panvk/`，驱动在游戏里直接读。每个游戏和“所有游戏”都有设置对话框：补帧、LSFG 运动搜索、补帧时的刷新率、限帧、浮层档位 / 位置 / 大小、各向异性。每个游戏一行显示驱动写回的 `<包名>.status`（上次运行的帧率、驱动版本、读到的设置）。平板上点过一遍：保存、恢复默认、所有游戏（§27）。
   - APP 0.3 的 GPU 锁频和 GPU 负载显示要 root，是可选的（§30、§31）。从 APP 点“启动游戏”时，APP 用 root 跑 `gpulock.sh` 锁 GPU 核心频率的 min / max，只在游戏在前台时锁，回到桌面、切走或游戏退出就放开；板温 42 °C 时只放开下限，上限不超过锁的频率。LOR 的 979.2 MHz 上限是调频器里的档位过滤，不在 min / max 里，脚本不写它，但锁在它上面照样生效（保持时 LOR 在 1593.6）。锁的进程先离开 APP 的 cgroup，否则 APP 在后台被冻结或强停时锁可能冻住或被杀（最坏情况测过，§30）。脚本测过：保持、退出时还原、过热放开（假板温）、被杀后由 `check` 还原、按 APP 的 `su -c` 写法启动、APP 冻结和强停后照样还原、按 Home 放开再回来重锁；chain408 里锁 748.8 MHz，19 次采样全是 748.8，游戏退出后限制还原。APP 没有 root，所以 APP 里只看过没有 root 时的界面。用户要用的话，先在 KernelSU 管理器里允许「G2 补帧」。
   - exp289–292 的驱动侧：性能浮层，真帧和生成帧上都画，锁频下开销在噪声内（§23、§24）。限帧，exp290 起在 present 之前等；限 30 加驱动补帧时 99.7% 的帧间隔是 16.7 ms，exp289 只有 77%（§25）；不补帧只限 30 时 1199 帧全是 33 ms（§29）。补帧时请求的刷新率，TOTKDroid 里请求 144 系统仍给 120（§24）。各向异性下限。共享文件夹白名单扩到 8 个开关，其他的照旧跳过（§22）。
   - GPU 占用不做进浮层：GPU 的 sysfs 节点不用 root 读不了（SELinux，§22），游戏进程没有 root。APP 0.3 在有 root 时显示频率和负载（§31）。
   - 平板现状：APP 0.3 已装，有「所有文件访问」，没有 root。DLL 在 `/storage/emulated/0/panvk/`，那里没有留 conf。`com.totkrecompandroid.status` 和 `io.github.freefrank.lostodyssey.status` 是测试留下的上次运行记录。

   还没做：
   - TOTKDroid 槽已是 exp295（2.70 §41）。LOR 槽仍是用户自己的库，APP 里补帧以外的设置要 exp289 起的驱动才生效；换 LOR 槽前问用户。
   - 一次生成多帧（LSFG 3 倍、4 倍）：驱动的 present 路径一次只插一帧，要改 present 和节奏，APP 里没放。
   - 浮层显示 GPU 占用：游戏进程没有 root，只能走 kbase 的性能计数器接口，树里没有现成代码。
   - 生成直接写进交换链图像，省掉拷出（约 0.6 ms，AFBC 有风险）；降低提交的 CPU 时间；LSFG 和模式 3 的画质对比（同一段转视角录屏，看物体边缘和界面）。

   **厂商光流替换块匹配不做**（§18）：模式 3 的块匹配在 1593.6 MHz 下只有 0.62–0.75 ms，换成厂商光流（§14：979 MHz 单次 0.4 ms GPU、0.7 ms wall）每帧最多省 0.4–0.8 ms，抵不上跨设备同步、载入厂商驱动和命名空间的风险。系统插帧（`libmivk.so` 里的 NFRU、着色器插帧、AFME）要游戏的深度和运动矢量，不能通用（§13）。厂商光流的用法（`costFormat` 必须填 `R16_UINT`）留在 `tools/vulkan_optflow.c`。补帧要再快，从混合（0.85–1.17 ms）和金字塔下手。
1. **LOR 1080p 120 fps 的收尾**（2.70 §10–§12）。测试条件下已能到 120。剩下：把 `K=1` 的三项（`PANVK_G2_WSI_STORAGE=0`、`PANVK_G2_CRC_BPP=8`、经 `PANVK_G2_SETENV` 传 `LO_DEPTH_ONLY_KEEP_COLOR=1`）也设成 LOR 进程里的默认值，用新包不加任何属性、只改画质跑系统调频确认 120；用户同意后再装进 LOR 驱动槽（槽里现在是用户自己的库，以 `lor-orig.so` 为准）并改 `settings.ini`（`frame_rate=120`、`vsync=0`、`bloom=0`、`antialiasing=0`、`shadow_resolution=1`、`anisotropic_filtering=4`、`ambient_occlusion=0`），16:9 窗口和 60% 缓冲是 chain391 的 `wide=1 down=60`。exp283 装进槽之前的验收：不加属性锁频跑一轮，每帧应约 8.65 M（说明按进程名生效）；chain390 单跑值 162（之前只跑过 226）；截图对比 2 和 162。下次第一轮先用 exp283、关动态阴影的组合 3、不加任何属性，看不靠 `K=1` 能不能到 120。慢启动（整轮 70–90 fps）的原因没有查：今天锁频的轮里没有一轮整轮慢，只在系统调频时出现；下次分开试只锁 DDR、只锁 top 时钟域，`tools/work/c397` 里同一设置的快慢两轮日志可以直接对比（本地）。驱动侧试过、没有收益的：AFBC 原样拷贝、memory group 12、flush ID、`PAN_G2_LATENCY=1`、`PAN_G2_UNIFORM_SELECT=4`（慢 2.8%）、游戏加速档位、`VT_TRACK` 位 5 / 6；pass 合并估计最多 2–3%，没有做。把 LOR 移出游戏加速列表能让系统不再限 979.2 MHz，但也去掉了小米的过热限帧，由用户决定，不要自己改。
2. **TOTK 户外的绝对帧率（现在在做）**。和原厂比的目标早已超过（山洞约 8.2 倍，户外 13–18 倍，2.69 §138），之后只和自己的上一版比。监视堡在 exp292 上受 GPU 限制：GPU 一直 1593.6 MHz、负载 98%–99%，渲染线程只占 73%（2.70 §33）。每帧 32.7 M 周期里 tiler 14.7 M，其中 12.4 M 在等位置着色器（等内存，DDR 锁 9600 时降到 7.1 M）；三个迭代器基本串行。
   - 已做：exp293 让 tiler 和前面 pass 的片元重叠（TOTKDroid 进程里 `VT_TRACK` 默认 226），每帧周期 −5.8% 到 −8.7%，系统调频监视堡 48.42 → 49.58 fps、卡卡利科村 43.94 → 46.45（2.70 §34、§35）。exp294 去掉渲染线程两处原子操作、exp295 让计算队列上驱动自己的拷贝写明范围（计算队列的 `unknown` 等待清零），帧率都在噪声内（§37、§38）。
   - 顶点队列的等待这条线做完了（§36、§39、§42）：`EARLY_VS=0` 没有收益；剩下的 draw 等待来自 TOTKDroid 把整个 2.1 GB 客体堆当一个存储缓冲区绑给片元和顶点着色器，按地址分不开。稳态下每帧约 16% 的片元绘制用的着色器（133 个）含写这个堆的 store，几乎每个 pass 都有；`VT_TRACK` 位 10 让提交时的等待少一半，但每帧周期和帧率没变，默认不开。
   - TLB 走不通：客体堆是 4 KB GPU 页，每帧约 25 万次 MMU 请求、7.3 万次 L3 页表读；kbase 自己的内存不接受 `MAP_FIXED` 和 `mremap`，dma-buf 后端没有大页。
   - 顶点着色器的占用率不是限制（§40）：能驻留的顶点 warp 减半，每帧周期和位置着色器的等待都不变，所以 16 寄存器档先不做（开关生效只在代码上确认，没在运行时读回；做法记在 §40）。位置着色器在等内存，DDR 锁 9600 时等待从 12.4 M 降到 7.1 M（§33），但 DDR 由系统调频决定，驱动不动厂商配置。
   - exp295 让渲染线程里驱动的占比从 14.9% 降到 11.5%（§41），帧率没有因此变化：省下的 CPU 被游戏自己用掉，GPU 负载 91%–98%。
   - 纹理布局看过了（§43）：TOTKDroid 的压缩纹理里只有 ASTC 8×8 等非 4×4 块的是 LINEAR（最大的是一张 121 层 1024² 的 ASTC 8×8），exp300 让它们也平铺（`PANVK_G2_TILED_BLOCKS` 默认 1，游戏内读回确认生效），TOTK 里测不出差别；exp300 合成回归 44 项、`astccheck.sh` 120 例全过，没有装进槽。
   - 下一步：监视堡在系统调频的 DDR（平均约 5.5 GHz）下卡在 DDR 拥塞上（§44）。同一构建 DDR 5472 → 9600 每帧 GPU 周期少 27%，读写流量不变，降的是 L2 到外部总线的阻塞（写通道每帧 7.9 → 2.0 M 周期）。驱动侧能做的是少写：每帧着色器 LSC 写 6.8 M beat、渲染目标回写 4.9 M beat，先拆清 LSC 写里 varying、位置、片元写客体堆各占多少。`EXEC_STARVE_ICACHE` 不当方向：它的单位不是核心周期，随 DDR 摆动约 25% 而 `GPU_ACTIVE` 不动，缩短代码也没让它降（2.69 §14、chain310）。
   - 标题场景卡在应用给剧情定的 30 fps；用户 2026-12-19 决定保持 30，驱动不替应用关掉。生成的帧不算在帧率里。补帧可以继续做的：实测延迟；系统限帧时的重试更短；快速转镜头时人物轮廓和火苗边缘的误差。
3. **泛化到 TOTK 以外的游戏（现在在做）**（用户 2026-12-21 的 `/goal`：持续优化性能并覆盖大部分游戏）。能加载我们驱动的只有 TOTKDroid、LOR 和 Eden。测试游戏是 Eden 里的《星之卡比 探索发现》v1.0.0（`01004D300C5AE000`，`SwitchDroid/rom`），加 60 帧金手指（ChanseyIsTheBest 的 NX-60FPS-RES-GFX-Cheats，build ID `D9BA7DB72FFAFECD`，放 `load/01004D300C5AE000/<名字>/cheats/`，只放 `[60 FPS]` 一段）。脚本：`tools/device/eden/krun.sh`（一次站立加走动，`averageFPS` 和截图）、`kdiag2.sh`（诊断）、`kprof.sh`（每线程 CPU 剖析，符号化用 `tools/cpuprof_syms.py` 和 WSL `/root/syms/<tag>.so`）。
   - 已改成所有应用的默认值：exp305 push set 进地址追踪，exp309 push set 参与 UBO 提升，exp311 事件命令不再冲掉所有子队列推迟的等待，exp312 `VT_TRACK` 2274（计算队列上的缓冲拷贝按范围决定是否等片元队列），exp314 `KBASE_INFLIGHT_FRAMES` 2。卡比站立帧率：exp305 28.5 → 2274 约 35 → 两帧在途约 38（2.70 §47–§49）。TOTK 上 2274 不回退（chain428）。
   - 卡比的瓶颈（§49）：两帧在途后录制 CPU 不在关键路径上（k434 空转不掉帧）。GPU 忙碌九成是调频维持的，少干活时先降频：k438 给附件定价，G-buffer pass 不预载也不写回颜色 −21% 周期只 +4% 帧，所有 pass 不载入不写回 −63% 周期 +23%（深度测试随之变了，不是干净的上限）。每帧约 300 个 pass，大多 1–2 个 draw，pass 之间是 Eden 就地更新常量缓冲的 4 KB 拷贝（计算队列）和几道屏障。
   - 发布的默认值有同步问题，exp318 起修了（§49）：v15 的 `RUN_IDVS2` 用 Deferred 模式，varying 在片元队列处理到 draw 时才着色，`VT_TRACK` 位 11 让拷贝跳过片元等待时没算顶点着色器读的内存。`vulkan_vtdep` 的 `dvs-vb` 在 exp316 上 85 / 192 错（c440），exp320 上 0 错（c441）。修后卡比帧率不变（k440，38.21 对 38.15），但每秒约 1050 次拷贝重新等片元；`PANVK_G2_IDVS_EARLY=1` 不用等，却慢 2.6%，默认不开。
   - pass 合并（现在在做，`PANVK_G2_PASS_MERGE`，默认 0，写法见 [KNOBS.md](KNOBS.md)，数字见 §49）：卡比七成多的 pass（每帧约 255 个）能接着前一个的片元作业做。合成测试里拆一个 pass 的 12.4 µs 降到 0.4–0.5 µs（原厂同样付 12 µs）。exp326 修好了合并后读到旧像素的错误（屏障的只读缓存失效录在被留住的作业前面）。还差：卡比 A/B（`tools/device/chains/k451.sh`）、TOTK 不回退，然后决定默认值。预期锁频 +5–10%，系统调频下个位数低段。
   - 默认设置里另外五个同步错误（§49，和合并无关，每个都有 `vulkan_vtdep` 用例）：计算、顶点着色器采样刚画的图读到旧像素（三种屏障写法，exp328 修）；片元着色器写前面 pass 还在读的内存（exp328）；pass 采样自己的目标时后一个 pass 先改写了（exp329）。exp323 及更早的驱动都有，推荐驱动要换成 exp329 或 exp330。
   - 正在跑（平板 12-22）：exp329 的验收（`tools/device/chains/gates.sh`，输出 `sgtotk/seq453.txt`）→ 卡比合并 A/B（`k451.sh`）→ exp330 的验收和录制线程 CPU 剖析（`seq456.sh`，exp330 = exp329 加有序的范围登记，见 §49）。之后：TOTK 不回退（`chain386.sh`，exp323 对新版合并关 / 开），再定 `PASS_MERGE` 的默认值。
   - 试过不用的：驱动录制线程（`record.thread=2`，Eden 里更慢）；计算队列上的拷贝不等顶点队列（`skip.pairs=64` 定价没有收益）；`idvs.early`（上面）。
   - 推荐驱动换成 exp323（`3029b7d7af43bbf29e4ea0cdb5ac051a`，含 exp320 的 DVS 同步修复；合成全过，卡比 38.19 fps）。exp320 在 TOTK 上和 exp314 的差距不超过约 2%，没有分辨出来（chain442）。
   - UBO 提升这条线不用再做：剩下没提升的都是动态下标的读（k441）。BC1–BC7 是 v15 原生解码，速度见 2.70 §50。
   - 测完要恢复 Eden：清 `debug.mesa.*`，`sh edenback.sh` 换回用户的 `test62`（库 md5 `dba5ef1e5fbd24d0e24c5fb3c9b27d89`），`edenpad.sh stop`，`eden-before` 改名留底，删掉平板上的截图和 `eden/exp3*.zip`。
   - 编译耗时（§46）：剩下的大头是稀疏冲突数组的二分查找和 `g2_try_slack` 的多次整编，再做要先在语料上证明输出不变（`tools/cttry.sh`）。
4. 应用升级后重新确认导入仍然自动打开（日志里要有 `guest heap imported … 2144 MB`）。
5. GPU 侧剩余差距每千三角形约 1,100 周期，同频下 3.5%–4.5%（§132），现在不影响 TOTK 的实际帧率；只有在不限帧或更重的场景受 GPU 限制时才值得做。已估价、不做的：
   - 命令缓冲开头和结尾的等待（上限约 4 个百分点，§132）：提交时由 CPU 比较前一个命令缓冲留下的写入和后一个的访问，冲突时才插屏障；改动大，搁置。
   - if 摊平上限（§117）、分支 reconverge（§116）、带检查的访问（§115）、组内队列优先级（§118）、属性读取提前（§115 b）。不要再从静态差别出发挑编译器改动，先用运行时计数确认它在热路径上。
   - pilot（顶点侧上限约 2.4%，§130；片元侧静态估算约 1.5%、上限 3.6%）、编译选项（§119–§122）、每个 draw 单独的栈描述符（§124）、noperspective 的 W 读回（§130）。缓冲拷贝单独一个硬件队列没有定价（§121）。
   - 每线程寄存器 16 档（§123、§124）；tiler 迭代器空转约一半来自 varying 超过 80 字节的 draw（§125、§126、§130）；每个 pass 的 GPU 固定开销已和原厂一样（§120）；录制 CPU 时间多约 65%，不影响帧率（§91）。
6. 原厂 shader 二进制在 `tools/work/vsnap290`（chain290，本地、不进 git），用 `vshader.py` 看；小用例可以用 `BUFBENCH_DUMP` 加 `mbs.py` 直接对比两边对同一个 shader 的编译结果。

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
- LOR 1080p 120（2.70）：AFBC 原样拷贝（游戏里慢约 2%）、`PANVK_G2_MEM_GROUP=12`、`PANVK_KBASE_FLUSH_ID=0` 对 1、`PAN_G2_LATENCY=1`、`PAN_G2_UNIFORM_SELECT=4`（慢 2.8%）、游戏加速档位 0 / 2（上限还是 979.2 MHz）、`PANVK_G2_VT_TRACK` 位 6–8（+0.7%，噪声内）。系统调频下的 fps 不能做几个百分点的 A/B。
- “静态指令数 3.6 / 3.7 倍”这种比值。它是静态指令的比值，不等于执行时间（见 0.5）。

## 5. 还没解决的旧问题

- **2026-12-10 全库只读审计**（[AUDIT-2026-12-10.md](AUDIT-2026-12-10.md)，58 条）：2026-12-20 对照现在的代码过了一遍（2.69 §137）。默认路径上能出错的三条在 exp253 修了：空提交提前发信号、顶点 `gl_ViewIndex`、队列组出错后 sync file 不触发；脚本和回归用例的几条更早就修了。留着没修的：blend shader 的采样号寄存器（r29，只影响 MSAA 加 blend shader，修法会占所有片元 shader 一个寄存器）、同一进程两个设备时出错通知可能被另一个设备读走、tiler heap 用尽时 `SHARED_SB` 的行为（没有安全的测法）、内存不足和超时这类少见路径。

LOR 时期的其他未决项（审计里没修的默认路径问题、没上平板的测试、记录冲突）原文在 [archive/HANDOFF-2026-12-14.md](archive/HANDOFF-2026-12-14.md) 的 0.5 节。

## 6. 文档放置

| 文件 | 内容 | 怎么写 |
| --- | --- | --- |
| 本文件 | 当前状态、下一步、约束、不要重复的实验 | 状态变了就改写；被替换的整版需要留底时复制到 `archive/HANDOFF-<日期>.md` |
| [EXPERIMENTS-2.01-2.51.md](EXPERIMENTS-2.01-2.51.md) | 2.1–2.51（2026-12-07 至 12-10，以 LOR 为主） | 已封存 |
| [EXPERIMENTS-2.52-2.68.md](EXPERIMENTS-2.52-2.68.md) | 2.52–2.68（12-11 至 12-13，转向 TOTK） | 已封存 |
| [EXPERIMENTS-2.69.md](EXPERIMENTS-2.69.md) | 2.69 §1–§140（12-13 至 12-20） | 已封存 |
| [EXPERIMENTS-2.70.md](EXPERIMENTS-2.70.md) | 2.70 起（12-20 起，LOR 1080p 120 fps） | **新实验追加在这里**：同一节续编号（§1、§2…），换主题时开新节 2.71。超过约 1000 行另开 `EXPERIMENTS-2.<N>.md`，并更新本表 |
| [KNOBS.md](KNOBS.md) | 全部开关、默认值、各方向的测量结果 | 加开关、改默认时同步 |
| [BUILD_AND_TEST.md](BUILD_AND_TEST.md) | 构建、送到平板、链脚本、回归、离线分析、测量注意事项 | 流程变了就改 |
| [DATA_LAYOUT.md](DATA_LAYOUT.md) | 目录职责，哪些在 Git 里 | |
| [AUDIT-2026-12-10.md](AUDIT-2026-12-10.md) | 2026-12-10 全库只读审计 | 已封存 |
| [../device/README.md](../device/README.md) | 设备端脚本，链脚本在 `../device/chains/` | |
| [archive/](archive/) | 旧交接快照、PRoot 时期的构建文档、更早的状态 | 只作背景，链接保留归档时的写法 |

章节号（“2.63 §5”“2.69 §74”）是稳定编号，提交说明、脚本注释和开关表都引用它们，不要重新编号。`python tools/docs/check_links.py` 检查文档里的相对链接和锚点。
