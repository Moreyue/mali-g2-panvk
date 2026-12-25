# 实验记录 2.71（2026-12-23 起）

接在 [EXPERIMENTS-2.70.md](EXPERIMENTS-2.70.md) 之后（那份到 §56 封存）。“2.71 §N”指本节编号列表的第 N 条。

Policy marker: biblioklept

### 2.71 2026-12-23 APP 的放大核功能

用户 2026-12-23 同意给「G2 补帧」APP 加一个要 root 的放大核功能。起因是 2.70 §55：录制线程放到 `cpu8–9` 有用，但只有 root 能做，驱动里做不了。

1. **放大核：帧更匀，但整机多耗约 0.5 W；选错线程会从 59 帧掉到 38 帧，所以每次移动都要比较前后**（驱动 exp414，《星之卡比》走动，CPU 限在热机的 1804 / 1497 MHz，dmesg 0）。
   - **哪个线程放上去有用**（`big573`、`big575`，`kuclamp.sh`，一段 25 秒，绑到 `cpu8–9` 并给 `uclamp.min` 1024，系统按 512 算）。24 ms 以上的帧数，一格两个数是两轮：

     | 放到 `cpu8–9` 的线程 | 它原来占一个核 | 24 ms 以上的帧 | averageFPS |
     | --- | --- | --- | --- |
     | 不动（`big573`） | | 186、173 | 58.8、59.0 |
     | 不动（`big575`） | | 193、267 | 58.5、57.4 |
     | `VulkanWorker` | 46% | 98、69 | 60.6、61.1 |
     | `GPU` | 73% | 219、263 | 58.1、58.0 |
     | `CPUCore_0` | 66% | 841、797 | 38.5、36.5 |
     | `CPUCore_1` | 42% | 969、965 | 38.8、38.8 |
     | `CPUCore_2` | 37% | 906、902 | 36.9、36.6 |
     | `GPU` 和 `VulkanWorker` | | 453、413 | 53.6、54.7 |

   - 同样的活在 `cpu8–9`（1.4–1.5 GHz）上要跑得久得多：`VulkanWorker` 从 46% 变成 78%，`CPUCore_1` 从 42% 变成 73%。录制线程和别的线程是前后脚，慢一点不要紧；客体核互相等，慢一个就全慢。所以“忙不忙”“等多久”都分不出该移谁（五个线程各等 1%–6%），只能移了再看。
   - **脚本的做法**（`tools/g2fg-app/assets/bigcore.sh`，不按名字选）：每 3 秒读一次 `schedstat` 和 SurfaceFlinger 的 `--latency`（最近 127 帧）。每千帧有 30 帧以上比中位数长 35%，而且忙线程合计有 8% 以上的时间在排队，算一次；满足的比不满足的多出 5 次，就移动“换算到大核后占用不超过 60%”里最忙的那个。两秒后慢了 8% 以上，立刻还回去，这次游戏里不再试它；连续两次慢 3% 以上，也还回去；8 次以后迟到帧少了 15% 就留下，没有的话再看 8 次才还，过一阵再试。线程自己限过核的不动，不改系统的频率上限。没有迟到帧时只看帧，脚本自己约占一个小核的 3%。
   - **自动档的效果**（`big575`，前一版规则，还没有“两秒就还”）：两轮都自己选中 `VulkanWorker`，24 ms 以上的帧 67、49 个，61.2、61.6 帧/s。
   - **长一点的对照**（`k576`，`klong.sh BIG="3 4 7 8"`，每分钟前 20 秒站着、后面走动；功率是充电器加电池放电）：

     | 分钟 | 放大核 | 24 ms 以上的帧 | averageFPS | 整机功率 |
     | --- | --- | --- | --- | --- |
     | 1、2 | 关 | 274、270 | 60.1、60.4 | 7.99、7.90 W |
     | 3 | 开，走动后才移 | 222 | 60.8 | 8.35 W |
     | 4 | 开 | 151 | 61.2 | 8.55 W |
     | 5、6 | 关 | 240、275 | 60.6、60.3 | 7.96、8.06 W |
     | 7 | 开，走动后才移 | 202 | 60.8 | 8.17 W |
     | 8 | 开 | 146 | 61.4 | 8.68 W |

     整分钟都移着的两分钟，偏长的帧比关着的四分钟少约 45%，功率高 0.5–0.8 W（平均 8.62 对 7.98 W，约 8%）。提交 `b3f3276` 里写的“不多耗电”是错的：当时把电池放电当成充电减掉了（方向在 2.69 chain352 就核对过，要相加）；`big573`、`big575` 各段的功率只存了相减后的数，作废。averageFPS 会略高于 60，原因没有查，比较时看帧间隔。
   - **多耗的电和 `uclamp` 给多少无关**（`big585`，热机频率，走动，每段 25 秒，两轮；功率是充电器加电池放电）：

     | `VulkanWorker` 在 `cpu8–9`，`uclamp.min` | 24 ms 以上的帧 | 整机功率 |
     | --- | --- | --- |
     | 不动 | 179、257 | 8.23、8.09 W |
     | 1024（系统按 512 算） | 76、129 | 8.81、8.58 W |
     | 300 | 75、38 | 8.76、8.49 W |
     | 0，只绑核 | 131、61 | 8.71、8.54 W |

     三档都多 0.3–0.6 W。300 和 1024 的效果分不出高低，默认改成 300。
   - **凉的时候不动，也不影响游戏**（`k584`，系统调频，走动，每隔一分钟开一次）：开着脚本的三分钟里 24 ms 以上的帧 6、1、2 个，不开的 13、0、0 个，功率 9.71、9.55、9.69 对 9.28、9.68、9.72 W，没有移动任何线程。
   - **系统把频率上限放回去时先还**（`big584`）：上限两次看到高了 3% 以上就归还，再按新的情况判断。不加这一条的话，卡比里忙线程凉的时候也有 18%–20% 的时间在排队，永远到不了“不排队就还”的 4%，移过去就一直占到退出，而那种状态没有量过。
   - **别的游戏读得到帧**：TOTKDroid、LOR 都有 SurfaceView，`watch` 读到约 60 帧/s；没有 SurfaceView 的游戏改看它的其他图层。读不到时状态是 `noframes`，APP 显示“读不到游戏的画面”。
   - **还原**（`bigcoretest.sh`，`big577`、`big582`）：每一步后数游戏里“只能在最大的核上”和“带 `uclamp`”的线程，都回到 0。停止；脚本被 `kill -9` 后跑 `check`；按 Home（放开）再回来（重新移动）；移动着时强停游戏（脚本自己退出，状态文件删掉）。
   - **选错时**（`big578`，一份改过的副本先选 `CPUCore_1`）：移过去 3 秒后读到 33 帧/s，还回去；12 秒后改移 `VulkanWorker`，迟到帧从 154‰ 降到 70‰，留下。
   - **Eden 切到后台再回来会崩，和这个功能无关**（顺带发现）：它切走时自己暂停，回来要点屏幕中间的播放键。点了以后不一定活着：开着放大核时第二次崩（`big581`），完全不开时第一次就崩（`big582`），再关掉异步呈现是第二次崩（`big583`）。三次栈里都没有我们的驱动；两次是 `Swapchain::Destroy` 用到已经释放的 `Surface`（`pthread_mutex_lock called on a destroyed mutex`），一次是呈现线程里的空指针。没有在原厂驱动上试过。玩的时候不要切走，先在游戏里存档。
   - **APP 0.4**：界面在平板上点过（没有 root）：开关能保存、能显示，列表里加了 Eden。APP 会用的那几条命令用 root 照原样跑过一遍（启动、状态、放开）。
   - **TOTK**：标题画面没有一个线程占到 20%（最忙的 16%），功能不会动；户外没有试。
   - **从 APP 启动走通了**（`big590`，用户在 KernelSU 里允许以后）：“检查 root”能读到频率和板温；在 Eden 的设置里打开放大核、点“启动游戏”，小米先弹“G2 补帧 想要打开 Eden”，允许后 Eden 打开。脚本以 root 跑，在根 cgroup 里，凉的时候不动，限到热机频率后移了 `VulkanWorker`，强停游戏后自己退出，状态文件删掉。
   - **判断太早**：`big590` 里移动后每千帧迟到 138 → 125，被当成没变好还了回去。同一局里再跑（`big591`）：300 是 159 → 80，1024 是 168 → 96、114 → 66，都有效，所以不是 300 不够。迟到帧随走到哪里变（同一段路里 57–196），移动前只看 3 次、移动后只看一轮太少，改成上面的 5 次和最多两轮。“连续 5 次”又太严：排队的比例在 10% 上下晃，断一次就从头数，`big592` 第二次启动后约 70 秒才移，所以改成断一次只退一步，门槛降到 8%。改完两次启动（`big593`）都及时移了并留下：161 → 57、135 → 114。之后又加了一处“没有合适的线程就不移”的判断，装到平板的就是这一版，再跑一次（`big594`）：启动后十几秒移动，179 → 58，留下；移动着时强停游戏，状态文件和脚本都没有残留。效果每次差别不小，看走到哪里。
   - **没有测的**：热机时长时间开着，多出来的约 0.5 W 会不会让系统更早降频，抵掉好处；卡比以外的游戏；中间温度（1968 / 2044 MHz）下的收益。

### 2.72 2026-12-23 DroidDeck 能不能用我们的驱动（只看源码和试编，没有上平板）

1. **结论：机制能用，现在的包不能直接用。** DroidDeck 在 Android 上跑 ARM64 Linux 版 Steam，源码和提交号见 [SOURCES.md](../../references/SOURCES.md)。
   - **它怎么用 Turnip**：一个驱动包里有两个库。`android/` 是 bionic 版，负责把画面送上屏幕；`linux/` 是 glibc 版，Steam、gamescope、Xwayland 和游戏都用它。在 Mali 上选整包时，屏幕那半自动用系统驱动（`gpu/DriverBundle.kt`），所以我们只需要给出 Linux 那半。
   - **我们的包为什么不行**：现有的 `libvulkan_panfrost.so` 是 bionic 版，放进 `linux/` 会因为没有 `libc.so.6` 被拒（`gpu/LinuxVulkanDriverManager.java`）。
   - **不用改它的 APK**：主线已经接受 `libvulkan_panfrost*.so`。`manifest.json` 的 `tag` 要能匹配 `PanVK-[A-Za-z0-9]+(-[A-Za-z0-9]+)*`，例如 `PanVK-Mali-G2`，否则不会打开非 Adreno 的那套设置（`gpu/DriverPairs.kt`）。自动选择不认识 G2-Ultra（`gpu/GpuInfo.kt`），要手动选包，并关掉 Venus 和 Mali 桥。
   - **试编通过**：exp414 的源码（`f58b54e`）用 NDK r29 的 clang 加 Ubuntu noble arm64 sysroot，`-Dplatforms=wayland,x11`，编出 20 MB 的 glibc 版库。有三个 ICD 入口和 Wayland、XCB、Xlib surface，最低要 glibc 2.38，17 个依赖库都在 DroidDeck 的 `tools/gamescope/runtime-sonames.txt` 里。驱动代码本身没有改就能编；**没有加载过，更没有跑过**。
   - **试编时补的东西**：树里删掉了桌面用的 `src/loader`、`src/x11`、`include/pci_ids` 和几个 Vulkan 头文件，从上游 `afe44173` 拿。它比我们的树新，要退两处：`linux-dmabuf` 协议改回 `unstable`，`presented_callback` 去掉 `flags` 参数。正式做应该取和我们树同一时期的版本。`wayland-scanner` 用的是 1.24，套了一层报 1.22 的脚本。目录在 WSL 的 `/root/ddeck`。
2. **还差什么**
   - **DRM 主节点，小改**：kbase 路径只报 render 节点，gamescope 要主节点。`get_drm_device_ids()` 里把 `primary_rdev` 设成同一个 `/dev/mali0`，在试编目录里编过，没有进驱动。DroidDeck 会把这个节点绑到 `/dev/dri`。
   - **DXVK（D3D9、D3D10），大改**：逐项对过 v3.2.1 的 `dxvk_device_info.cpp`，硬性要求里我们只缺 `geometryShader`、`fillModeNonSolid`、`multiViewport`、`shaderClipDistance`、`shaderCullDistance`。后四项 DroidDeck 的兼容层会对 Wine 游戏顶替（线框画成实心、只留第一个 viewport，画面可能不对），**`geometryShader` 没人补**，缺它 DXVK 连 D3D9 的设备都不建。我们的几何着色器模拟只接了 v6–v9。兼容层只对 Zink 隐藏几何着色器，DXVK 会照用。
   - **D3D11 还要细分着色器**：`tessellationShader` 不是硬性要求，但没有它 DXVK 只报 D3D 功能级别 10_1（`d3d11_features.cpp`），要 11_0 的游戏起不来，兼容层也不补。我们在 v15 上没有。zenithblue 的相关补丁约 3500 行，建在它的几何着色器那套上。
   - **可参考的实现**：zenithblue 在 v11 的 `patches/csf-v11/` 里做了，相关补丁约 4800 行，它自己说 v15 没有完全支持；`patches/mesa-27/` 有移到 27.0-devel 的一份，和我们同一个大版本。我们的 `csf/` 改过很多，不能直接套。
   - **vkd3d-proton（D3D12），更后面**：还缺 `transformFeedbackQueries` 和 `robustImageAccess2`。
   - **不用跟的补丁**：`Drivers/` 给 Turnip 打的补丁几乎都是 freedreno 专用。动到公共代码的，`linux/0007` 是默认关的游戏帧同步，`nir/0001` 只影响设了 `max_offset_shift` 的 ir3，`tu/0007` 是 Turnip 的 descriptor heap。`droiddeck-nonadreno-drivers` 给 PanVK 打了三个：DRM 主节点我们要补；provoking vertex 的地址我们已经是 64 位；`sync_file` 句柄泄漏在它那份代码里，我们没有那段，自己的实现没有专门查过泄漏。
   - **没有验证的风险**：gamescope 和系统驱动之间共享 dma-buf 的格式和 modifier、Xwayland 重绘；别人的 PanVK 在 G925 上有过 Steam 黑屏和花屏。补帧和显示节奏的代码只在 Android 版里编，Linux 版没有。
3. **值不值得做**：同芯片在 DroidDeck 上现在走 Mali 桥，报告差别很大。issue #3973 里是 6–10 fps，Venus 约 8 秒后 Steam 退出；MaliBridge 的 README 里 Portal 2 是 40–50 fps，Titanfall 2 是 57–83 fps。都是别人的数字，我们没有测。
   - **建议的顺序**：先补主节点、加 Linux 构建和打包，在平板上只看 Steam 界面和一个原生 Vulkan 程序能不能出画面。出得来，再决定做不做 v15 的几何着色器和细分着色器。试编脚本在 `/root/ddeck/scripts`。
4. **显示要用的几处补齐，离线走通（exp416，`0d38cbb`；没有上平板）**。用户 2026-12-23：先离线开发，先做到正常显示。
   - **构建**：`sh tools/wsl-build.sh <标签> --droiddeck` 先编 Android 版，再用同一份源码编 glibc 版，合成一个 DroidDeck 整包（`tag` 是 `PanVK-Mali-G2`）。做法见 [BUILD_AND_TEST.md](BUILD_AND_TEST.md#droiddeck-整包)。
   - **驱动改动，都只影响非 Android**：`/dev/mali0` 同时报成主节点；交换链默认不给 AFBC（`PANVK_G2_WSI_AFBC` 在 Linux 上默认 0），带 AFBC 的外来图像不能用时返回错误而不是断言；查询 dma-buf 的内存类型时不再真的导入一次；内核不能从 dma-buf 导出 sync file 时，呈现前改在 CPU 上等画完；GPU 已经画完时 sync file 是 −1，当作成功。
   - **proot 会让驱动认不出 GPU**：它改写 `/proc/self/fd` 里的链接名，`/dev/mali0` 看起来像 `/dev/dri/renderD128`。现在名字对不上时再比设备号。
   - **离线检查**：[tools/fakekbase](../fakekbase/) 用 `LD_PRELOAD` 假装内核，在 `qemu-user` 里跑 arm64 的库。提交立刻算完成，什么都不画。`check.sh` 三种情形（正常、内核没有 sync file、打开 AFBC）都通过：vulkaninfo 走完，gamescope 要的扩展齐全，dma-buf 导出再导入，Wayland 交换链 FIFO 和 MAILBOX 各 60 帧。
   - **对照**：第 1 条里没有改过的试编版，同一个检查在主节点、AFBC、sync file 三处失败，`vkQueuePresentKHR` 返回错误。所以不改这些，画面出不来。
   - **没有验证的**：真机内核接不接受这些请求、画出来的像素对不对、gamescope 本身、X11 直接呈现（DRI3）。游戏经 gamescope 的 WSI layer 走 Wayland，不靠 DRI3。
5. **v15 几何着色器做完，离线走通（exp417，`19ce3a2`、`608d8c6`；没有上平板）**。整包 `panvk-mali-g2-droiddeck-exp417-608d8c6-c5567e4d.zip`，SHA256 `00025a30…5bef06`。
   - **做法**：移植上游 Mesa（`afe4417`）的 `src/poly`。顶点着色器改成计算着色器，把输出存进内存；几何着色器要写内存、或顶点数事先算不出来时，再跑一个计算着色器；最后用硬件的顶点阶段读回结果来画。间接绘制的内存由 GPU 从 128 MB 的堆里分，不够时丢掉这次绘制。
   - **和上游不同的地方**：计算队列和 VT 队列之间走我们的共享 scoreboard 令牌（`BARRIER_SB`），不用 sync object。计数器有多少位不知道，只见过原厂用到 3，设 8 时出过问题，所以加了限流：每 3 次这样的绘制，VT 用 entry 0 给计算队列一个令牌，计算队列最多领先约 6 次绘制。
   - **默认值**：`PANVK_G2_GS` 在 Linux 版默认 1，Android 版默认 0，Android 上报告的特性不变。
   - **离线检查**：`tools/fakekbase/geometry.c` 用 7 种管线、10 种绘制（带索引、间接、带计数、restart、实例、有邻接的图元、写内存、写 layer），另有 300 次连续绘制和二级命令缓冲，开 assert 的库和正式库都通过。`tokens.py` 按反解出来的命令流模拟三个队列互相等待：9 次提交没有死锁，也没有剩下的令牌，单个 entry 最多同时 6 个。
   - **不支持的**：multiview 里的几何着色器（跳过并记一次日志）、图元查询（只计不带几何着色器的绘制）、transform feedback。
   - **没有验证的**：画出来的像素、真机上的等待、性能。entry 0 在真机上没有用过，如果卡死，先用 `PANVK_G2_GS=0` 对照。
6. **v15 细分着色器做完，离线走通（exp418，`6239dc4`；没有上平板）**。整包 `panvk-mali-g2-droiddeck-exp418-6239dc4-ca56ab3f.zip`，SHA256 `7f8e91eae4ad1060e1f81b9d2f9cb6510eb35ca65c9d1b71583781f556426ea0`。
   - **做法**：顶点着色器、TCS（每个 patch 一个工作组）、细分器（`libpan/tess.cl`：数索引、前缀和加分配索引、写点和索引）依次在计算队列上跑，每步之间等前一步。没有几何着色器时，TES 编成硬件顶点着色器，按堆里的 32 位索引画；有几何着色器时，TES 再编一份计算版，把输出存进内存，接第 5 条的路径。
   - **大小**：直接绘制由 CPU 算好并分配，间接绘制由 GPU 算。点和索引都从 128 MB 的堆里分，堆在每个命令缓冲第一次用到时清空；放不下的绘制整个丢掉，不会越界。一个命令缓冲里细分量很大时会少画。
   - **绕序**：细分器产生的三角形都是顺时针。TES 要逆时针、或原点在左下角时翻一次（两者都有就不翻）：没有几何着色器时翻正面的判断，有时由 TES 交换顶点。
   - **默认值**：`PANVK_G2_TESS` 在 Linux 版默认 1，Android 版默认 0，Android 上报告的特性不变。
   - **顺带修了几何着色器的两个错误，exp417 里还有**：剔除和线段状态按输入的图元类型判断，应该按几何着色器输出的类型；二级命令缓冲比主命令缓冲先用到堆时，堆的地址还是 0。
   - **离线检查**：`geometry.c` 加了 9 种细分管线（三角、左下原点、四边形、等值线、点、不光栅化，以及后面接三种几何着色器），和 7 种几何着色器管线一起跑，另有两组各 300 次连续绘制和二级命令缓冲。两个开关的四种组合、开 assert 的库和正式库都通过；`tokens.py` 看 18 次提交，没有死锁，也没有剩下的令牌。
   - **不支持的**：multiview 里的细分、图元查询、transform feedback、`primitiveTopologyPatchListRestart`。
   - **没有做的**：DXVK 硬性要求里剩下的 `fillModeNonSolid`、`multiViewport`、`shaderClipDistance`、`shaderCullDistance` 仍由 DroidDeck 的兼容层顶替（`tools/venus/layer/mali_compat.h`）：裁剪距离用片元丢弃，和我们会用的办法一样；线框画成实心、只留第一个 viewport、剔除距离忽略。
   - **没有验证的**：假内核不执行着色器，所以画出来的像素、细分的形状、真机上的等待和性能都没有验证。先用 `PANVK_G2_TESS=0` 对照。
7. **上平板（exp419，`f697cf7`，2026-12-24）：画面对了，Steam 登录界面能显示**。整包 `panvk-mali-g2-droiddeck-exp419-f697cf7-16758b0c.zip`，SHA256 `1f1577ee5a379c5076454f5168f18e5bb6ef998e3be19754390ee0469abf01f7`，取代 exp416–exp418。
   - **和原厂逐像素比**（`tools/vulkan_gstess.c`，几何和细分的管线乘各种绘制，161 例，Android 库）：第一次有 130 例不一致，修完剩 11 例。这 11 例全是 `vkCmdDrawIndirectCount`：原厂的结果和它自己画同样内容的 `vkCmdDrawIndirect` 不同，我们和后者差 0 个像素。着色器写内存的次数全部一致。间接绘制的 9 种用例各单独跑 4 次，像素数每次相同；内核没有 GPU 错误。
   - **修了五处**：几何堆的描述由 CPU 写完没有刷缓存，间接绘制大多画出 0 个像素；片元阶段的 `gl_PrimitiveID` 在 v15 上预载在 r6，编译器按旧位置读；片元着色器读不读 `gl_PrimitiveID` 判断错；几何着色器的计数版和光栅版重复写应用的内存；带 restart 的三角扇顶点次序不对。
   - **Linux 库在真内核上**：`present`（创建设备、dma-buf 导出再导入、Wayland 交换链 FIFO 和 MAILBOX 各 60 帧）和 `geometry` 全部通过。第 5、6 条担心的卡死没有出现。
   - **DroidDeck 0.8.0085**：上屏用我们的 Android 库（合成线程的日志里是 panvk 建的 3408×2272 交换链），gamescope、两个 Xwayland、Steam、steamwebhelper 用我们的 Linux 库（看进程加载的库）。约 9 秒出第一帧。登录界面的文字、二维码、半透明、模糊背景和移动焦点时的白底高亮都和原厂驱动那次一样（看截图比的，没有逐像素比）。看了约两分半钟，每 10 秒显示 150–260 帧，没有设备丢失和 GPU 错误。关掉 APP 重开再进一次，结果相同。
   - **第一次看到的画面不算数**：Mali 桥接是开着的，画面由原厂驱动画。驱动方式还是 Auto、又没有它认识的组合时，DroidDeck 会自己把桥打开（`DriverMenus.kt` 的 `useMaliFallback`）。这次先关桥、后导入，桥就被重新打开了；导入以后再关，关掉 APP 重开也还是关的。会话日志 `graphics-report.txt` 的 `path:` 要是 `open driver pair (PanVK / RADV)`。
   - **DroidDeck Proton 没有装上**：它查 GitHub 发布页时得到 HTTP 403，界面显示 “Will retry”，和驱动无关。`compatibilitytools.d/droiddeck-proton-arm64` 里只有 32 KB 的启动脚本。它装上之前，Windows 游戏多半跑不了。
   - **没有验证的**：DXVK 游戏（要先登录 Steam）、桌面模式、性能、长时间运行。Zink 提示缺 `shaderClipDistance`，登录界面上看不出影响；按源码，兼容层在有 `WINEPREFIX` 的进程里自动打开，会顶替这一项，没有实际看到它工作。
8. **第一个 DXVK 游戏能玩：ICEY（Unity，D3D11，exp419，2026-12-24）**。用户登录 Steam、DroidDeck Proton（`DroidDeck-Proton 11-19.8`）自动装好以后测的，驱动和设置同第 7 条，没有走 Mali 桥。
   - **画面**：标题画面正常，用户自己玩了一段，没有看到错误。
   - **帧率**：1280×720，刚进标题的几十秒里合成器每 10 秒显示 1047–1200 帧，最后两段是 1200 和 1199，也就是跟满 120 Hz。没有测游戏里的帧率、功耗和温度。
   - **路径**：游戏进程加载我们的 Linux 库和 DroidDeck 的兼容层。兼容层的日志写着正在顶替 `fillModeNonSolid`、`multiViewport`、`shaderClipDistance`、`shaderCullDistance`，第 7 条里没看到它工作的那一项补上了。DXVK 报最高功能级别 11_1，游戏用 11_0。
   - **报错**：DXVK 日志里没有 Vulkan 错误或设备丢失；内核只有 tiler heap 的回收提示，没有 GPU 错误。
   - **没有验证的**：游戏有没有用到几何着色器和细分着色器（没有查）、3D 大作、D3D9、D3D12、长时间运行。
9. **Steam 的音量 HUD、QAM 和通知把游戏盖成黑色：原因在 Steam 和 DroidDeck 的设置，不在驱动（exp419，2026-12-24；还没有修）**。
   - **现象**：ICEY 里按音量键或打开 QAM，HUD 以外的地方全黑；游戏照常约 119 帧/秒，HUD 收起后画面恢复。没有 GPU 错误。
   - **透明在哪里丢的**：`tools/xalpha.c` 读 X 窗口内容，只统计数字，不存画面。Steam 的 overlay 窗口是 depth 32，但盖在上面的网页子窗口全是 depth 24，读回的像素里没有一个透明的，QAM 打开时 66.4% 是不透明黑。所以送到 gamescope 之前就已经不透明。
   - **为什么**：Steam 的 `webhelper.txt` 每次建 overlay 都写 `Browser requested transparent background, but it is not supported`，`webhelper_gpu.txt` 写 `Disabled/CompositingCommandLine`。命令行里的 `--disable-gpu-compositing` 是 DroidDeck 加的（`DD_STEAM_SOFT_COMPOSITING=1`）。X 服务器有 12 个 depth 32 的 visual，都带 8 位 alpha，所以不是我们的驱动缺格式。
   - **为什么 DroidDeck 要关**：“Steam interface: GPU drawing” 这一项在 Mali 上只对 G715 开放（`SessionPrefs.kt` 的 `MALI_GPU_COMPOSITING`），其他 Mali 上隐藏，存成“开”也会被清掉。理由是一台 Mali-G615 手机用 PanVK 打开它，steamwebhelper 一启动手机就重启。上游到 2026-12-24 没有改。
   - **没有验证的**：打开 GPU 合成后 overlay 会不会变透明；我们的平板会不会也重启。这要绕过 DroidDeck 的保护，没有试。
10. **试了打开 Steam 网页的 GPU 合成：没有重启，但 overlay 没变透明，还把内存占满，已还原（exp419，2026-12-24，用户同意后试的）**。
   - **做法**：不用改启动脚本。DroidDeck 会读 `Android/data/com.droiddeck.launcher/files/droiddeck-env`，写 `DD_STEAM_SOFT_COMPOSITING=0` 和 `DD_WEBHELPER_ARGS=--no-zygote --in-process-gpu -AudioServiceOutOfProcess --use-gl=angle --use-angle=gl`。它只在会话启动时读一次，读完就删掉，重启会话即还原。
   - **没变透明**：GPU 合成确实开了，但 Steam 自己的合成线程报 `CreateOutputWindow: failed to acquire a gl context`，退回 `System` 模式，仍然写“不支持透明背景”。为什么拿不到 GL 上下文还没有查；走 Mali 桥的那次会话（同一天 16:59）是 `OpenGL` 模式，没有这个报错。
   - **内存**：约两分半钟后内核报整机内存不足，杀掉 steamwebhelper，当时它的 `file-rss` 是 6.8 GB；自动重开的那个 35 秒后是 4.4 GB。用原来的设置重开，同一个进程是 0.6–0.7 GB。匿名内存只有 70 MB 左右，多出来的都记在 `file-rss` 里，没有查到是谁分配的（后来查清了，见第 11 条）。
   - **帧率**：用户看到 Steam 界面在 80–110 之间跳。那段时间合成器每 10 秒平均 95–103 帧，系统因内存压力在杀后台应用，之后掉到 45–58。原来的设置下界面多数时候只有 15–36 帧，本来也不到 120；同一天 ICEY 在原来的设置下大多是 119–120。
   - **影响**：试的这几分钟里，系统杀掉了包括 QQ 在内的一些后台应用。
11. **内存占满的原因查清并修好，overlay 变透明了（exp420，`01f3528`，2026-12-24）**。整包 `panvk-mali-g2-droiddeck-exp420-01f3528-cd594dd6.zip`，SHA256 `5964296e4818640ca42ebcd131a2c5e68112dc14340ddeed5a6d1a94fc396887`，取代 exp419。
   - **谁分配的**：我们的驱动。带 `VK_IMAGE_CREATE_MULTISAMPLED_RENDER_TO_SINGLE_SAMPLED_BIT_EXT` 的图像，驱动会多留 2×、4×、8×、16× 四份，合起来是 31 倍；驱动一报告支持这个扩展，zink 就给几乎所有贴图加这个标志。分配日志里，256×256 的贴图占 7.75 MB，1280×720 的渲染目标占 109.28 MB。
   - **修法**：Linux 版默认不报告 `VK_EXT_multisampled_render_to_single_sampled`，Android 版不变。开关是 `PANVK_G2_MSRTSS`。
   - **对比**（`tools/glxalpha.c` 的 `loop`，300 帧，进程的 `RssFile`）：只用贴图 447 → 93 MB，只用渲染目标 497 → 74 MB，五种操作全开 476 → 88 MB。
   - **更正第 10 条**：多出来的内存不是映射到 CPU 的。进程只映射了 287 MB，`RssFile` 却有 646 MB，所以没映射的 GPU 内存也算在里面（按这两个数推断，没有查内核源码）。
   - **为什么拿不到 GL 上下文**：Steam 的合成线程要 OpenGL 4.3，zink 在我们的驱动上只报 2.1，因为缺 `VK_EXT_transform_feedback`、`multiViewport`、`shaderClipDistance`、`shaderFloat64` 等。现在用 `MESA_GL_VERSION_OVERRIDE=4.3` 和 `MESA_GLSL_VERSION_OVERRIDE=430` 让它照报 4.3。这只是改了版本号，缺的功能还是缺；会话里所有用 GL 的程序都会受影响。
   - **真会话**：Steam 日志是 `Loaded GL 4.3`、`mode: OpenGL`，不再写“不支持透明背景”。ICEY 里打开 QAM，左边能看到游戏画面；`xalpha` 读到 overlay 窗口 63.9% 是全透明的像素（之前 0%）。steamwebhelper 稳定在 550–730 MB，可用内存 4.2–5.2 GB，平板没有重启。
   - **帧率**：Steam 首页约 117 帧/秒（第 10 条里原来的设置多数时候 15–36），QAM 打开时 102–108，ICEY 标题 120。
   - **没有验证的**：音量 HUD 和通知没有单独看（和 QAM 是同一种窗口）。启动时 `webhelper.txt` 有 22 条 `X Error`（`failed to create glx pixmap for window`），画面上没看出影响，没有细查。
12. **Tiny Glade 进场景就卡死 GPU：已修好；所有 DX12 游戏现在都建不了设备，原因也查清了（exp422，`7a6690d`，2026-12-24）**。整包 `panvk-mali-g2-droiddeck-exp422-7c5b25f-f400669a.zip`，SHA256 `1cd3de2f563bf426a819650d9cf5d8e8d41c78d70df9af854133cd762ba2fe16`，取代 exp420。它编自提交前的工作树，驱动源码和 `7a6690d` 相同。
   - **现象**：Tiny Glade Demo（Windows 版，直接用 Vulkan）加载画面正常，进场景几帧后 GPU 被内核重置，游戏报 `ERROR_DEVICE_LOST`。exp420、exp421a、exp421b 各复现一次，平板没有重启。
   - **怎么定位的**：新开关 `PANVK_G2_MARK` 指出卡住的是一个间接 dispatch，工作组数是 1645038821（垃圾值），GPU 真的在一个个跑。`PANVK_G2_MARK_DIR` 存下它前面各步的缓冲区，在电脑上重算，第一处错在 `grass_tile_bundle_count`：有的 tile 一根草都没有，却算出 830。
   - **原因**：这个着色器自己越界。共享数组有 64 个元素，64 个 lane 都去算前缀和，后 32 个会访问第 64–127 个。我们把各工作组的共享内存紧挨着放，越界的写就落进同时运行的别的工作组。
   - **修法**：v15 上 4 KiB 以内的共享内存每份多留一倍空位，不按游戏区分。开关 `PANVK_G2_WLS_PAD`，Linux 版默认开，Android 版默认关。
   - **验证**（`vulkan_csrun`，256 组，40 次）：关着时 `grass_tile_bundle_count` 有 39 次和第一次不同，开着时每次相同，并和原厂一致；`nani_prefix_sum_unsorted_instances_per_atlas_entry` 也是这样。以前只跑 1 组和 3 组，所以没发现。`grass_bundles_prefix`、`grass_tiles_prefix`、`nani_subtotal_prefix_sum` 在 256 组时开着也不稳定，但原厂也一样，因为各组抢写同一个缓冲区；只跑 1 组时三个都和原厂一致。
   - **Tiny Glade 现在**：1280×720，画面正常，约 20 帧/秒，5 秒里每次读到 GPU 都在最高频 1593 MHz，瓶颈应该是 GPU（没有量占用率）。游戏占 1.86 GB，整机可用 3.9–4.2 GB。只看了开场的草地，前后两次共几分钟，没有长时间玩。
   - **设成常驻**：DroidDeck 里显示驱动和运行时驱动都选了 exp422，`droiddeck-env` 留着第 10、11 条的四行，桥和 Venus 都关。重启会话后，Tiny Glade 里打开 QAM 能看到游戏，steamwebhelper 约 500 MB。
   - **Bright Memory: Infinite Ray Tracing Benchmark 跑不了**：默认启动弹出“您的系统不支持 DX12”。vkd3d-proton 建设备时至少要求 `transformFeedbackQueries` 和 `robustImageAccess2`（`libs/vkd3d/device.c`），我们在 v15 上没有 `VK_EXT_transform_feedback`，`robustImageAccess2` 也报告为不支持，和第 1 条里列的一致，所以**任何 DX12 游戏都一样**。这是对照源码得出的，vkd3d 的日志没能打出来；装着的 v3.2 和主线在这一段相同；同一段里其他硬性要求我们都报告了支持，扩展表全是可选的，后面的步骤会不会再失败没有查。
   - **它的 DX11 模式**：加 `-dx11` 能建好设备和交换链，约 21 秒后自己退出，两次都这样，没有崩溃记录和 GPU 错误，屏幕上没看到它的窗口。原因没有查。这个测试本身要光线追踪，我们的驱动没有。
   - **没有验证的**：多留空位对性能的影响；越界超过一倍、或共享内存大于 4 KiB 的着色器不受保护；Android 版打开这个开关后的游戏表现。
13. **DX12 设备能建起来了，Bright Memory 以 DX12 进到标题页；顺带修好两个和 DX12 无关的老毛病（exp423f，`192b3ca`、`56aa59a`、`8408913`，2026-12-24）**。整包 `panvk-mali-g2-droiddeck-exp423f-56aa59a-59ad9d14.zip`，SHA256 `b7909a3b37595dcb3059420837328d6e8b117171749a6e2fde4ac5fa4b916e4f`，取代 exp422。它编自提交前的工作树，驱动源码和 `8408913` 相同。第 1、5、6、12 条里“没有 transform feedback”“没有 `robustImageAccess2`”的说法以本条为准。
   - **补了什么**：`VK_EXT_transform_feedback`（用计算着色器做，顶点、细分、几何三种最后阶段都行）和 `robustImageAccess2`。开关 `PANVK_G2_XFB`、`PANVK_G2_ROBUST_IMAGE2`，Linux 版默认开，Android 版默认关。
   - **和原厂比**（Android 库打开这两个开关）：`vulkan_xfb` 220 组里 12 组不同。11 组是原厂在条带里奇数三角形的顶点次序不合规范，1 组是原厂把 `vkCmdDrawIndirectByteCount` 向上取整。另有 62 组内容相同、只是图元次序不同。`vulkan_imgrobust` 224 组全过，`vulkan_gstess` 和 exp422 逐字节相同，GPU 报错 0 次。
   - **逐采样着色一直是错的**：v15 不再把采样号和 centroid 号交给片元着色器，我们读到的恒为 0，所以 `gl_SampleID`、`gl_SamplePosition`、`sample`/`centroid` 插值全都当成采样 0。现在从 coverage 算出来。所有开多重采样并用到这些功能的程序都受影响，不限于 DX12，Android 版也一样。新工具 `vulkan_sampleid`：原厂 24/24 对，exp423f 24/24 对，修之前的 exp423c 在当时的 16 组里错 12 组。
   - **没有绘制的渲染过程会漏掉 resolve**：源图不保存、只做 resolve 时，驱动没有发片元作业，目标图保持原样。现在会发。
   - **vkd3d-proton 自带的测试**（v3.2 编成原生 arm64，在平板上直接跑）：`create_device`、stream output、查询、几何和细分、`multisample_rendering`（以前 4 处失败）、`multisample_resolve`（以前 346 处失败）现在都是 0 失败。exp423c 上跑了 29 个，后来的两版只重跑了和多重采样、建设备有关的 5 个。
   - **还不过的两类**：`pipeline_statistics` 6 处，因为没有 `pipelineStatisticsQuery`；`viewport_index_robustness` DXBC、DXIL 各 25 处，因为 v15 只报告一个视口。
   - **Bright Memory**：默认启动不再弹“不支持 DX12”，画面正常，DroidDeck 的浮层写 API 是 VKD3D，约 119 帧/秒，停在“正在检测您的电脑是否满足 RTX 运行要求”。不久后它自己退出，没有崩溃转储，内核里没有 GPU 报错。用户查明：这个测试在硬件不支持光线追踪时拒绝运行，所以不是驱动出错，也不能再拿它测 DX12。
   - **平板断线**：第二次启动它之后，平板的网络断了约两分钟，自己恢复。平板没有重启，内核里没有 GPU 报错，没有查网络为什么断。
   - **DroidDeck 会话两秒就退出**：和驱动无关，换回 exp422 也一样。gamescope 刚启动就认为它的子进程已经结束。在 `droiddeck-env` 里加一行 `DD_HANDOFF=`（关掉它把客户程序交给预开进程的机制）就能正常启动，为什么会坏还没查。
   - **已知没有处理的**：条件渲染期间，准备 transform feedback 的计算不受条件控制；multiview 里不捕获；着色器有 `Xfb` 模式却没有任何输出时查询给 0。
14. **Tiny Glade Demo 开场视角从约 20 帧到稳定 60 帧，别的视角会更低，见第 15 条（exp432a，`ada3e56`–`5322cb8`，2026-12-24）**。整包 `panvk-mali-g2-droiddeck-exp432a-35b5e3d-912f0340.zip`，SHA256 `ce8d707208c3c397a2059ccedc0e86b4d6f2044a9ab05bbf33f95cec3dc444eb`，取代 exp423f；它编自提交前的工作树，驱动源码和 `5322cb8` 相同。1280×720，默认画质，开场的草地。热机（板温 49–53 °C，CPU 上限 1.5 GHz）下 正式导入的包、游戏原来的设置（垂直同步开）：连续 9 分 17 秒平均 60.1 帧，98.2% 的帧恰好隔两次刷新，三次的 0.7%，最长四次。板温 50–52 °C 时平均 60.0；52 °C 以上（最后 3 分半，到 52.7 °C）平均 59.6，最低的一段 58.9，GPU 每帧 16.7 ms，已经没有余量，再热可能还会低一点。凉机 64–68 帧。exp431b 关垂直同步时连续 8 分 20 秒平均 60.2 帧，最低的一段 58.5。**要同时抬高 DDR 和 L3 的频率**（root 跑 [memclk.sh](../device/memclk.sh)）；不抬时同一个驱动是 45–50 帧。
   - **每一步**（同一场景，前后都是热机，但温度不完全相同）：

     | 改动 | 结果 |
     |---|---|
     | 多条间接绘制只为真正执行的绘制准备 push uniform（`PANVK_G2_IND_FAU`） | 20 → 40 帧 |
     | shuffle、归约、扫描各用一条 `CLPER`（`PAN_G2_QUAD_CLPER` 位 1） | 景深着色器 2.95 → 0.63 ms、9.76 → 1.11 ms；40 → 48 帧 |
     | 间接绘制的 push uniform 改从会回收大块的池里分配 | 主线程里驱动加内核的占比约 35% → 17%，帧率不变 |
     | Linux 上按 `vkQueuePresentKHR` 计帧，在途上限才真的是 2 帧 | 主线程不再每帧等上一帧做完；热机 47–52 帧 |
     | 计算着色器里互不依赖的读取一起发出（`PAN_G2_LATENCY` 位 5） | `_ssgi_upsample` −20%、`_gi_trace` −5%，其他不变 |
     | 每个线程都对同一地址做的原子操作，每 warp 只做一次（`PAN_G2_QUAD_CLPER` 位 2） | 生成花草的那一段 3.6 → 1.5 ms |
     | 不超过 32 字节的 `vkCmdFillBuffer` 由命令流写（`PANVK_G2_FILL_CS`） | 每帧约 142 次，帧率看不出变化 |
     | DDR 下限 9600、L3 下限 2140 | GPU 每帧 19.7 → 14.5 ms；46 → 60 帧，但有停顿 |
     | 游戏的 GPU 组用低一级优先级（`PANVK_KBASE_GROUP_PRIORITY=3`） | 停顿从最长 133 ms 到没有 |
     | 录制线程的门槛在 Linux 上从 75% 降到 45% | 三次刷新才出一帧的比例 14% → 约 1% |
     | 片元着色器也按延迟重排（`PAN_G2_LATENCY` 位 6，exp432a） | 垂直同步开着：每帧 GPU 16.51 → 15.79 ms，三次刷新才出的帧 1.2% → 0.3–0.8%（开关各两次，每次 7 段） |

   - **为什么要抬 DDR**：系统按带宽投票，DDR 在 4200–9600 之间跳，跟不上一帧里一阵一阵的负载。锁定后每帧周期少 26%，和 TOTK 户外的 27% 相同（2.70 §33）。各档的帧率：9600 加 L3 2140 是 62.2，9600 加 L3 941 是 59.9，只抬 DDR 52.2，7500 是 52.6，5472 是 46.8，都不抬 45.8（各 5 秒）。小米的逐帧调频只管 Android 游戏自己的画面层，管不到 DroidDeck。
   - **100 ms 停顿的原因**：kbase 对同优先级的组每 100 ms 轮换一次。在途上限修好以后游戏连着两帧占满 GPU，DroidDeck 的 `RenderThread` 不到 1 ms 的作业最多等了 129 ms；游戏降一级后最多 1.5 ms。用环境变量给整个会话降级不行，gamescope 也会被降，它的作业还是会等约 40 ms。以前在 LOR 上试组优先级没有收益（2.53），那时一帧里 GPU 有空档。
   - **没有收益的**：顶点位置着色按延迟重排（`PAN_G2_LATENCY=5`）；抬 CPU 最低频率；把主线程绑到 `cpu8–9`（热机时上限太低）；锁 `gpufreq_top`；`cpu_eco_mode=false`、`input_lag_reduction`、垂直同步开关。
   - **逐 pass 看，没有单独一处特别浪费**：DDR 锁 9600 时每帧 GPU 约 15 ms，其中三张阴影图的顶点约 2.2 ms、两个主 pass 约 5 ms、计算约 7 ms。计算 pass 里着色器核心占用大多在 95% 以上，三个队列基本不重叠。让计算不等无关的片元作业，上限约 1.6 ms，要逐个资源跟踪，没有做。
   - **离 120 帧还差多少**：GPU 每帧要从 15 ms 降到 8.3 ms 以下，主线程自己还有约 10 ms 要跑。`resolution_scale` 减半时也只有 72–74 帧（GPU 每帧 12.1 ms），因为顶点和一部分计算不随分辨率变。所以这个画质下到不了 120，第 15 条量了下限。
   - **检查**：用打开 Linux 默认值的 Android 库跑，和 Linux 版是同一份源码。`vulkan_syncfuzz` 5000 个随机程序全对，其中 3500 个用小 fill（新开关 `SYNCFUZZ_SMALLFILL=1`）；故意跳过屏障时 100 个里错 70 个，说明测得出错。`vulkan_vinput` 240 个全对。110 个片元着色器开关位 6，画面哈希相同。`subgroup.comp` 和 `atomic_slots.comp` 和原厂一致（原厂跑 `u8` 时自己崩，没有对照）。`vulkan_gstess` 和 exp422 逐字节相同，`vulkan_imgrobust` 224 组、`vulkan_sampleid` 24 组全过，`vulkan_xfb` 还是第 13 条那 12 组不同。GPU 报错 0 次。
   - **没有验证的**：只看了开场这一个场景，没有盖房子，也没有长时间玩；抬高 DDR 和 L3 的耗电没有量；这些 Linux 默认值在别的 DroidDeck 游戏里只看过 ICEY（D3D11）的标题画面，正常，120 帧。
15. **Tiny Glade 能不能到 120 帧：真实渲染到不了，加补帧可以显示 120；另外更正第 14 条的“稳定 60”，它只对开场视角成立（exp432a，2026-12-24）**。驱动没有改动。热机，DDR 和 L3 抬高（`memclk.sh`）。
   - **真实渲染的下限**：把负载压到最低（关景深、关垂直同步、关 `input_lag_reduction`，GPU 锁 1593.6 MHz），每次重启游戏后量两段：

     | `resolution_scale` | 帧率 | 每帧 GPU | 提交间隔 | GPU 每帧空等 |
     |---|---|---|---|---|
     | 0.25 | 75 | 8.4–8.6 ms | 13.1–14.0 ms | 4.5–5.6 ms |
     | 0.1 | 75–78 | 8.3–8.5 ms | 13.1–14.2 ms | 4.6–5.8 ms |

     120 帧每帧只有 8.33 ms。CPU 每帧要 13–14 ms（温控把上限压到 1.5 GHz 左右），GPU 几乎没有像素时也要 8.4 ms，两边都超。原画质 GPU 是 16.6 ms。第 14 条量过，主线程里驱动加内核约占 17%，全省掉也不够。0.1 和 0.25 几乎一样，可能是游戏自己有下限，没有查。
   - **把没试过的两条路也用上，还是到不了**：分辨率 0.1，GPU 锁 1593.6 MHz，另外打开 `PANVK_G2_BARRIER_SKIP_PAIRS=130`（计算不等片元，不安全，只测上限）。当时板温只有 43–45 °C，CPU 上限 2.0–2.5 GHz，比热机宽松。

     | FEX 的 `TSO` | 帧率 | 每帧 GPU | 提交间隔 |
     |---|---|---|---|
     | 开（原设置，两次会话） | 83–90 | 7.4–7.8 ms | 11.2–11.9 ms |
     | 关 | 83–90 | 8.1–8.2 ms | 11.1–12.6 ms |

     重叠让 GPU 下限少约 0.9 ms；关掉 `TSO` 没有收益。DroidDeck 每次开会话都重写 `game-environment.json`，要在会话就绪后、游戏启动前改才有效。FEX 的其他省时选项 DroidDeck 已经开着。
   - **补帧**：DroidDeck 的“设置 → 显示 → 帧生成”选 `DD-FG 2×`，不需要别的文件。它在合成器里用同一个 GPU，所以游戏得留出余量。都用垂直同步：

     | 设置 | 开场视角，真实 → 上屏 | 重视角，真实 → 上屏 |
     |---|---|---|
     | 原画质 | 52–58 → 102–116（越热越低） | 没有量 |
     | 0.9，限 60 | 约 59 → 116.5–119.8（板温 52 °C） | 没有量 |
     | 0.8，限 60 | 60 → 119.8，连续 9 分钟，99.8% 的帧准时 | 51–52 → 95–104 |
     | 0.65，限 60 | 60 → 119.8 | 约 59 → 118.1，转镜头时 118.7 |
     | 0.5，限 60 | 60 → 119.4 | 60 → 119.1 |

     长跑只做了 0.8 的开场视角，其他每格是几秒到两分钟的短量。画面没看到明显错误，只看了几张截图。ICEY 自己能到 120，补帧会让开，但帧率从 120 掉到 113–116，所以这个全局开关不要一直开着。
   - **定下来的 120 配置**：`DD-FG 2×`，`resolution_scale` 0.6，关景深（`dof_enable: false`），限 60，会话里跑 `memclk.sh`。按下面的重视角连续量，热机：

     | 设置 | 时长 | 平均上屏 | 准时的帧 | 最低一段 | 转镜头时 |
     |---|---|---|---|---|---|
     | 0.6，开景深 | 6.6 分钟 | 118.4 | 98.7% | 115.0 | 115.2–119.4 |
     | 0.7，关景深 | 6.6 分钟 | 117.9 | 98.2% | 114.0 | 115.9–116.8 |
     | **0.6，关景深** | 5 分钟 | **119.6** | 99.7% | 117.9 | 119.7–120.0 |

     最后一行跑到板温 53.5 °C。开场视角是 117–120。不跑 `memclk.sh` 时重视角只有 92（0.65）和 98（0.5），开着景深量的。[tg120.sh](../device/tg120.sh) `on` 写这套设置并抬频，`off` 还原用户自己的设置；补帧要在 DroidDeck 里开关。2026-12-24 起平板上用的是这套。
   - **重视角**：按住顶部的右箭头 14 秒，镜头转到树丛后面贴着草地。不开补帧，垂直同步开：

     | `resolution_scale` | 重视角 | 转镜头时 | 开场视角 |
     |---|---|---|---|
     | 1.0 | **45.6** | 46.9 | 60 |
     | 0.8 | 55.5 | 56.9 | 60 |
     | 0.65 | 61.0 | 60.4 | 69 |

     原画质每帧 GPU 20.7 ms。和开场比，两个主 pass 的片元作业中位数 1.33 → 3.22 ms、1.15 → 2.31 ms，按 tile 分类的景深多约 2.7 ms（开场时没有近景要虚化，工作组数是 0）。都是近处的草和树叶占满屏幕带来的像素量，没有单独一个异常的 pass。

   - **真实帧率仍然是 60**，另一半是算出来的中间帧，操作延迟不会变成 120 帧的水平，补帧本身还会加一点，没有量。
   - **没有验证的**：盖了很多房子的场景；补帧的延迟和快速移动时的画面；`ZeroFG`、`LSFG` 两种模式。

16. **计算派发与小填充的同步（exp438a，2026-12-24）**。exp437b 的 10044 次冲突落在同一 64 字节区间，普通 dispatch 未命中。原来的 cdep.py 忽略了填充。计算队列现在分开记录已等完存储的直接写和着色器访问。只允许直接写之间省略对计算的等待，保留着色器与填充的冲突、别名、工作组共享内存、跨队列信号及缓存处理。位 14 仍默认关闭。
   - 平板 Android 库 `a7ca251988ed8675c00908fbdd2ca88c`，VT_TRACK=22754、FILL_CS=1。新增 `SYNCFUZZ_FILL_CHAIN=1`，普通描述符和 push 各 250 个，深度及 reset 600 个，secondary 及重复值 400 个，随机 push 400 个，合计 1900 个程序均通过。加位 13 的负对照 50 个全错。
   - 新增 `tools/zs-build.sh` 和 `vulkan_zs`，独立计算颜色、深度、模板和遮挡查询期望值。Mali 上 ZS_EXP=0 和 1 各 768 例通过。强制模式 2 的任意深度 LESS 对照有 128 个像素不符。主机 DZN 768 例通过。测试不覆盖多重采样。

17. **重视角短测与连续帧捕获（exp439a、exp439b，2026-12-24）**。Tiny Glade Demo 使用默认画质，保留景深和垂直同步。系统调频，不运行 root 脚本，不补帧。结束后已核对 `settings.ron` 和启动环境分别与原始备份和 `env8` 一致。
   - exp439a 在同一重视角交叉切换 `ZS_EXP` 的 0/1 和 `VT_TRACK` 位 14 的关/开（LIVE 槽 4 取 0/2）。四种组合按正序、倒序各一次，共 8 段，每段计数 2.3 秒，取 SurfaceFlinger 游戏层最后约 1.95 秒的呈现间隔。未加载 GFXReconstruct。下表按每个开关分别汇总，每个值取四段的平均。

     | 开关 | fps | 每帧 GPU 活跃周期（百万） | 每帧片元活跃周期（百万） | 每帧片元线程（百万） |
     | --- | ---: | ---: | ---: | ---: |
     | `ZS_EXP=0` | 42.46 | 37.57 | 12.23 | 9.46 |
     | `ZS_EXP=1` | 44.65 | 35.71 | 10.62 | 6.51 |
     | 位 14 关 | 43.44 | 36.72 | 11.43 | 7.99 |
     | 位 14 开 | 43.67 | 36.56 | 11.42 | 7.98 |

   - 保守深度提前剔除减少约 31% 的片元线程。各段帧间隔 P95 仍为 25.0–25.1 ms，未达到稳定 60 fps。位 14 的差异小于各段波动，尚不能确认收益。两项默认值均未改变。
   - 用 [frame_capture.py](../analysis/frame_capture.py) 按主机相邻 present 边界分组。开场连续 38 个区间，重视角连续 18 个区间，每个区间均有 476 次计算派发、13 个渲染作业、259 次绘制、127 个屏障和 148 次填充。GPU 记录和应用派发依赖记录均无缺失。重视角 480 ms 窗口另有 1823 个硬件计数器样本，丢失 0 个。异步录制下，区间内的命令可能跨提交。
   - exp439b 另外用 GFXReconstruct 捕获第 1600–1602 帧，共 313393737 字节。平板上用 [gfxr_index.py](../analysis/gfxr_index.py) 核对了起始快照、块边界和 3 次 present。快照有 411 次缓冲区创建、418 次图像创建和 514 次着色器模块创建。每帧有 2 次提交、238 次直接派发和 213 次间接派发。Vulkan 调用和驱动内部作业计数口径不同，采样时段也不同。捕获层会改变时序，不用这段数据比较帧率。游戏使用缓冲区设备地址，kbase 未支持按原地址重放。原始捕获和设备日志不入库。
   - 用同一份重视角数据在主机复核平板解析入口。6855519 字节的事件、7496176 字节的计数器返回 896 字节摘要，按需打包约 1.85 MB，解压后两份原始数据逐字节一致。GPU 时间戳并集中位数 24.89 ms，计算 13.15 ms，片元 6.49 ms，tiling 5.87 ms，各阶段可能重叠。间接派发 `462087f1` 的跨度中位数开场不足 0.001 ms，重视角 1.91 ms。两个窗口加载的诊断层不同，只用来定位热点。exp439c 将排空阶段的日志限制为性能记录，Android 和 Linux 均构建通过。
   - Resilio 同步后，主机和板端 SHA256 均为 `fb6eb5cef242e2cb737f228485d67f95acfc6629493ff33c3b38462c31c2d3c0`。GFXReconstruct f051b28 识别出 3 帧 1280×720，转换后逐行解析了 205836 次 Vulkan 调用（含初始状态），3 次 present 均成功。3 帧末尾均有 7 条连续的间接派发，其中第 6 条绑定管线 8842、模块 8653。解压模块的 24188 字节与本地 `_dof_fullres` 样本逐字节一致。与驱动侧相同的派发顺序及相邻工作组数对应，指向全分辨率景深。
   - WSL 的 llvmpipe 首次回放在创建设备时缺 `VK_EXT_image_drm_format_modifier`。用 `--remove-unsupported --swapchain offscreen --memory-translation rebind` 成功导出 3 张内容不同的 PNG，画面可辨认。回放器调整了推送常量中的地址，不能据此认定与 Mali 逐像素一致。计数器摘要和归档已在主机用原始数据验证，平板的 Tailscale 连接中断后未再实机运行新版摘要入口。

18. **收紧保守深度提前剔除条件（exp440a，2026-12-24）**。v15 的 Linux 版默认 `PANVK_G2_ZS_EXP=1`，Android 版仍为 0。位 1 强制提前剔除会出错，仍只用于负对照。两版均构建成功，平板继续用 exp432a。
   - 复用 §17 的三帧 Vulkan 捕获，按管线和片元着色器的 SPIR-V 声明核对。每帧 275 条绘制 API 调用中有 6 条使用 `DepthLess` 配 `GREATER`，均为单采样，未启用深度偏移或钳制，正反面的模板失败和深度失败操作均为 `KEEP`。这里只统计调用，未测实际剔除量。
   - 位 0 新增检查，缺少深度附件、开启深度边界测试或深度钳制、关闭深度裁剪、开启保守光栅化时均回退，并明确要求单采样。只提前剔除，深度更新仍在着色后。对写深度的片元着色器，启用 LIVE 映射或切换动态深度钳制、裁剪和边界测试时重新计算 DCD0、DCD2，避免沿用前一次绘制的剔除设置。
   - [vulkan_zs.c](../vulkan_zs.c) 增加 discard 前的逐像素 SSBO 原子计数、三组视口深度钳制范围及组合用例。主机 llvmpipe 跑一轮 864 例全部通过，跳过 0 例。强制 `early_fragment_tests` 的负对照有 3072 个像素不符。ARM64 测试已编译。§16 的 Mali 各 768 例和 §17 的重视角短测均来自旧版，exp440a 尚未实机验证。

19. **减少计算着色器的寄存器溢出（exp440b，2026-12-24）**。Android 和 Linux 版均构建成功。v15 的 Linux 版默认 `PAN_G2_SPILL=3`，Android 版保留 1。位 1 只针对寄存器分配情况，不匹配应用或着色器名称。
   - 常规编译选出可用版本后，若计算着色器的 SSA 溢出余量非零、需求超过 64 个寄存器、LCRA 迭代不超过一次，且溢出写入和读回都非零，沿用所选调度再试一次余量 0，LCRA 上限为一次。候选必须分配成功，总读写数和溢出代价都下降，写入数、读回数、寄存器分配档位、每线程临时存储（TLS）、指令数和代码大小都不增加，否则恢复原版。
   - 同一套模拟内核设备上对比 exp440a 和 exp440b。134 个计算着色器有 132 个可离线编译，`csbench` 因绑定不支持跳过 `generate_hzb` 和 `generate_mips`。新条件触发 7 次，采用 4 次，其余 128 个最终二进制哈希不变。
   - §17 的全分辨率景深着色器 `6f1dd5dd8a66e104` 从 2672 条指令、23 次溢出写入、24 次读回、96 字节 TLS 变为 2658 条、21 次写入、21 次读回、80 字节 TLS。实际使用的寄存器从 58 个增至 60 个，分配档位仍为 64。`72a2a95d73e37edc` 变体回退，二进制哈希不变。
   - 独立的[寄存器压力着色器](../shaders/spill_pressure.comp) 有 13 个标量版本，11 个采用候选。另测的 10 个向量版本均保留原结果。主机 llvmpipe 每个标量版本运行两次，输出稳定，[CPU 对照](../analysis/spill_pressure.py)核对 3328 个输出全部通过。以上只验证了离线编译选择及主机参考结果，尚未在 Mali 上核对新版着色器输出和帧率。

20. **离线复核完整的计算着色器样本（2026-12-24）**。给 [vulkan_csbench](../vulkan_csbench.c) 的纯编译模式补上定长描述符数组布局，省去每个绑定的资源初始化。用同一个 exp440b Linux 库对照 `PAN_G2_SPILL=1` 和 `3`，两组均编译 134/134 个样本，含 §19 跳过的两项。重试 7 个，采用 4 个，130 个最终代码哈希不变。原有 132 个样本的两组哈希均与 §19 对应结果一致。另用 llvmpipe 验证了单次派发路径。
   - 对 §19 的两条景深管线额外查询 `VK_KHR_pipeline_executable_properties` 并解码最终 v15 机器码。全分辨率版本减少了 9 条 `MOV.i32`、3 条 `LOAD.i32` 和 2 条 `STORE.i32`，其他操作码的数量不变。另一变体回退后，与 exp439c、exp440a 的代码 SHA256 相同。

21. **从已有窗口扣除作业重叠（2026-12-24）**。在主机运行 [frame_capture.py](../analysis/frame_capture.py) 的板端解析入口，复用 §17 的开场 38 个区间和重视角 18 个区间。按整个窗口的 GPU 时间戳排除其他计算、片元、tiling 作业重叠的部分。300 组随机区间与逐时刻枚举一致，两份归档均可无损还原事件和计数器，旧统计不变。
   - 重视角按区间平均，全分辨率景深 `462087f1` 的总跨度和无重叠时长均为 1.9013 ms。按总跨度排第二的 `d17d1580`（1.1799 ms）扣除重叠后不在前八。无重叠时长的第二、三位是 `e440997f`（0.9408 ms）和 `f70a52d1`（0.7454 ms）。开场 `e440997f` 为 1.0094 ms。跨度包含等待，不能据此推算加速量。
   - 三帧末尾 22 次派发的模块顺序相同，模块 7464、7950、8101、8653、8852 的 SPIR-V 分别与本地 GI 候选追踪、屏幕阴影、半分辨率景深、全分辨率景深和 TAA 样本逐字节一致。按派发顺序和工作组尺寸对应，`e440997f` 指向 GI 候选追踪，`f70a52d1` 指向 TAA。驱动时间戳与 Vulkan 捕获来自不同窗口。
