# 实验记录 2.69（2026-12-13 起）

从 [HANDOFF.md](HANDOFF.md) 拆出，原文未改。“2.69 §N”指本节编号列表的第 N 条。

Policy marker: biblioklept

### 2.69 2026-12-13 UBO 预载扩到写内存的 shader 和顶点（`PAN_G2_UBO_PUSH=7`）；AFBC 交换链（`PANVK_G2_WSI_AFBC=1`）；R32 用 AFBC、R11G11B10F 不用 YTR

均为 TOTK 标题场景、412.8 MHz、DDR 2750、每三角形；LOR 为 979.2 MHz、锁 DDR、每帧。

1. **`PAN_G2_UBO_PUSH` 位 2**（`b806a5e`，`a15be65` 默认 5，`1d182b9` 起默认 7）：带 SSBO 原子计数的片元 shader（`522a3d75` / 二进制 `08eaafce`）以前整支不做 UBO 预载，516 个 UBO 读走 `LD_PKA`，寄存器溢出到 TLS。位 2 打开后编译结果 spill 16:37 → 0:0，ls 136 → 43，指令 1157 → 1037；五个热点模块输出 hash 不变。chain180：`GPU_ACTIVE` 40.78 / 38.86 → 37.90 / 37.82，`LS_MEM_READ_FULL` 3.37 → 0.185（原厂 0.18），`L2_SNP_MSG_IN` 1.99 → 0.30（原厂 0.10），`L2_RD_MSG_IN_CU` 1.90 → 0.21。回归 36/0，画面正常。chain181：LOR 14.64 / 14.63 对 14.59 / 14.66 M，画面正常。这就是 codex 分析（`tools/work/astra3/`）指的 LSC 差距的主要来源。
2. **剩下的 spill**（chain183，123 个片元模块只编译）：还有 4 个模块 spill，`150da408` 928:895、`6206d0fd` 16:43、`2ad53eca` 7:19、`35e1a81a` 1:3。前三个在标题场景基本不执行（fsprof 计数不变），`35e1a81a` 只差 1:3。
3. **原厂交换链是 AFBC**（chain184，`dumpsys SurfaceFlinger` 的 buffer 列表）：原厂 TOTK 的 SurfaceView buffer usage `0xb00`，`fourcc/mod 875708993/576460752303423601`（`0x0800000000000071` = 16x16 + YTR + SPLIT + SPARSE），`compressed: true`；我们是 `0x20000b00`（带 `MALI_GRALLOC_USAGE_NO_AFBC`），linear。系统其他应用（桌面、壁纸）也都是这个 AFBC 布局。
4. **为什么 2.20 的 `WSI_AFBC=1` 没效果**：Android 16 loader 不调 `vkGetSwapchainGrallocUsage*`（exp158 加的日志一次都没打），交换链 usage 取自 format properties 的 `androidHardwareBufferUsage`，即 `android_ahb_image_usage`，那里一直带 NO_AFBC。exp158：`WSI_AFBC` 开时这里也不加；`panvk_image_get_explicit_mod` 接受 gralloc 的 `0x71` 布局（标志都是我们实现过的，只是不在我们自己挑的列表里）。
5. **chain185（exp158）**：`GPU_ACTIVE` linear 38.44 / 38.61，AFBC 36.21 / 36.06 / 35.85（−6.5%）；`L2_WR_MSG_IN_STALL` 12.5 → 6.5（原厂 4.9），`BEATS_WR_TIB` 20.4 → 18.1（原厂 15.7），`L2_EXT_WRITE_BEATS` 10.6 → 9.4。导入日志 `modifier 0x800000000000071 … layout 31455872 bytes, buffer 31461376 bytes`，无 header stride 警告，画面正常，dmesg 0。AFBC 交换链上 TE 为 0。
6. **LOR**（chain186）：开 `WSI_AFBC=1` 交换链仍是 linear（LOR 的交换链带 STORAGE，不能 AFBC），每帧 14.64 / 14.46 对 14.54 / 14.60 M，画面正常。
7. **exp159 默认 `WSI_AFBC=1`**（chain187）：回归 36/0；TOTK 24.80 fps，`GPU_ACTIVE` 34.47（这条链没有锁 DDR，不能和原厂的 30.65 比；锁 DDR 的对比以 chain185 为准，约 1.17–1.18 倍），SurfaceView buffer `usage 0xb00` AFBC；画面正常；exp159 装进 LOR 槽（exp156 备份为 `lor-exp156.so`），LOR 60 fps、画面正常；dmesg 0。
8. 剩下的差距（对原厂，exp161）：`ITER_FRAG_ACTIVE` 21.4 对 17.4，`COMPUTE_ACTIVE` 35.5 对 29.3，`ITER_TILER_ACTIVE` 5.9 对 4.0，`L2_EXT_READ_BEATS` 14.3 对 11.9，`LS_MEM_READ_SHORT` 9.4 对 4.6，`LS_MEM_WRITE_FULL` 1.8 对 0.65，TE（原厂每三角形 0.06，我们 0）。

9. **exp160**（`f2ab9e0`，chain188）：驱动自己分配的 AHB 图像继续带 NO_AFBC；只有格式查询在图像没有 STORAGE / HOST_TRANSFER 时去掉它。LOR 的交换链 usage 是 `0x21000b00`（STORAGE 对应的 `GPU_DATA_BUFFER`），所以仍是 linear，两个游戏都没调 `vkGetSwapchainGrallocUsage*`。`PANVK_G2_EMPTY_CLEAR` 位 1 不再要求 linear（AFBC 交换链上 57 次 convert、0 次 flush）。`GPU_ACTIVE` 36.07 / 35.50，exp159 36.15 / 35.94，原厂 30.44 / 30.56；回归 36/0，画面正常。
10. **`PAN_G2_UBO_PUSH=7`**（`1d182b9`，chain189 / 190 / 191）：`GPU_ACTIVE` 在同配置波动内不变，只有顶点侧变少。TOTK 四轮 `GPU_ACTIVE` 默认 36.12 / 35.32 / 35.93 / 35.75，7 为 35.38 / 35.42 / 35.87 / 35.75；`COMPUTE_ACTIVE` 38.1 → 35.5，`ITER_TILER_ACTIVE` 6.2 → 5.9，`LS_MEM_READ_SHORT` 11.3 → 9.4。`BDA_PUSH=7` 没有额外收益。LOR 每帧 14.70 / 14.72 → 14.63 / 14.51。回归 36/0，画面正常。
11. **exp161 默认验证**（chain192，锁 DDR）：回归 36/0；TOTK `GPU_ACTIVE` 35.92（同场原厂约 30.3–30.6），画面正常；exp161 装进 LOR 槽（exp159 备份为 `lor-exp159.so`），LOR 60 fps、画面正常；dmesg 0。
12. **片元线程**（c191，不占平板）：每三角形 `FRAG_SHADER_THREADS` 53.1 对原厂 45.6（+16.5%），光栅化 quad 一样（71.0 对 71.9），EZS / LZS 剔除相近；原厂开了 HSR 预处理（`FRAG_PRIMITIVES_OUT_PRE_PASS` 0.122、`FRAG_QUADS_HSR_BUF_EZS_UPDATE` 6.5），我们没有；`QUAD_FPK_KILLER` 33.0 对 23.0。每线程发射 9.5 对 7.4，`EXEC_INSTR_CVT` 90.4 对 38.9（2.3 倍）。`ITER_FRAG_ACTIVE` 的差距是线程多和每线程指令多两项相乘。**更正**：线程差不是 HSR 剔掉的（`FRAG_QUADS_HSR_BUF_KILLED` 只有 0.43）。按 quad 记账（c202）：我们 70.6 光栅化 − 17.1 EZS 剔除 = 53.5，着色 52.9；原厂 `FRAG_QUADS_COARSE` 69.2 − 16.5 = 52.7，着色 45.6，即 EZS 之后、着色之前还少了约 7 个 quad，我们约 0.6。剩下的候选是 forward pixel kill；`allow_forward_pixel_to_be_killed` 对写全局内存的 draw 两边都是 0（`sgfs3` 里 `522a3d75`、`c4c0d3cf` 的原厂 DCD0 `0x04911000`），`PANVK_G2_PK`（2.63）也不动线程数。
13. AFBC 交换链的覆盖：只验证了 TOTK 的 RGBA8 + `0x71`（整图写和 preload）；回归不会渲染到 `0x71`；延后清屏的 flush（`CmdClearColorImage`）在 AFBC 交换链上没跑过（TOTK 0 次）；`ANB_CRC=1` 的 −1.6% 是 linear 交换链上测的，AFBC 交换链上 TE 为 0，需要重测。
14. **`PAN_G2_UNROLL`**（`066ec0e`，默认 0，chain193 / 194）：原厂把 SMAA 权重 shader（`4-475519b1`）的边缘搜索保留为循环（308 字），我们按 `max_unroll_iterations=32` 全展开（764 条、122 块，每次采样前两条 MOV 搬坐标）。位 0 让行程数不确定、行程数 ≥ 3 的采样循环不展开。compile-only 扫 123 个模块只有这一个变（764 → 385，0 spill）；fsrun 输出 hash 相同；回归 36/0。TOTK 两轮 `GPU_ACTIVE` 35.14 / 35.36 对默认 35.24 / 35.30，`EXEC_STARVE_ICACHE` 只少约 0.5，画面正常。这个场景里看不出收益，默认不开。第一版没加行程数下限，把行程数 1 的结构化包装循环也留住了，几个大 shader 出现 spill。
15. **`PAN_G2_AFBC_R32` 默认改 7**（`71f81f7`，exp164）。chain196 用 `PANVK_G2_LOG_MODS` 列出 TOTK 的 491 次建图像：渲染目标和大部分纹理已是 AFBC，BC 纹理和 1×1 图像不走 AFBC，没压缩的浮点渲染目标只有 R32F 400×224（9 张）。chain195（exp163，两轮）：`GPU_ACTIVE` 默认 35.28 / 35.93，`afbc.r32=7` 35.10 / 34.93（约 −1.6%，2.64 在 linear 交换链上测到 −2%），`BEATS_RD_TEX_EXT` 26.0 → 23.2，`L2_RD_MSG_IN_STALL` 降到和原厂一样（2.9）。同链 `ANB_CRC=0` 无差别（AFBC 交换链上 TE 本来就是 0）。chain197（exp164 默认）：回归 36/0，TOTK 34.86，两张截图正常，装进 LOR 槽（exp161 备份为 `lor-exp161.so`），LOR 60 fps。chain198（LOR，每帧，exp164 对 `afbc.r32=0`）：14.80 / 14.78 对 14.67 / 14.62（约 +1%），纹理外部读 22.6 对 24.3，纹理缓存 L1 操作 +20%；同时 `COMPUTE_ACTIVE` +8%、`EXEC_STARVE_ICACHE` +13%。**更正**：这不是场景位置，chain203 按位拆开（两轮，每帧）：默认 7 14.80 / 14.74，0 14.65 / 14.68，3（只 R32 / RG32 走 AFBC）14.87 / 14.63，4（只去 YTR）14.30 / 14.64；`COMPUTE_ACTIVE` 位 0+1 开时 32.3–33.0，关时 29.5–29.9，`TEX_CFCH_NUM_DIRECT_PATH_OPERATIONS` 2.6 → 0。代价来自 R32 / RG32 走 AFBC。LOR 的这类图像：R32F 1920×1280、1728×1728，RG32F 960×640 两张（`sgtotk/c203/mods.txt`）。LOR 封顶 60 fps。之后按位分开测，默认改成 5，见本节 20。
16. **`PAN_G2_AFBC_YTR` 默认改 1**（`ab8a769`，exp165）：R11G11B10F 的 AFBC 不用 YTR。chain196 的清单里 TOTK 的 1920×1080、1600×896、800×448、400×224 B10G11R11 目标都带 YTR（`0x351`）；2.64 的合成测试里原厂这个格式的写回量等于我们去掉 YTR 后的量（2.64 时大目标还不是 AFBC，所以当时 TOTK 上测不出）。chain199（exp164，两轮）：`GPU_ACTIVE` 默认 35.25 / 35.25，`afbc.ytr=1` 34.82 / 34.45（约 −1.7%），原厂 30.79 / 30.43；`BEATS_WR_TIB` 16.85 → 16.28（原厂 15.6），外部写 −3%，纹理外部读 −3.6%。YTR 是可逆变换，AFBC 无损，不影响画面。chain200（exp165 默认）：回归 36/0，TOTK 34.85（单次），截图正常，装进 LOR 槽（exp164 备份为 `lor-exp164.so`）。chain201（LOR，每帧）：14.70 / 14.78 对 `afbc.ytr=0` 14.75 / 14.81，持平，画面正常。
17. 现在的差距（exp164 / 165 对原厂，每三角形）：`GPU_ACTIVE` 默认构建单次 34.85–34.86，chain202 两轮 34.74 / 35.07，原厂 30.4–31.0（约 1.13–1.14 倍）；YTR 在 chain199 同链里 −1.7%，默认构建里单独没有再测出，稳的证据是写回 −3%；`ITER_FRAG_ACTIVE` 20.3–20.9 对 17.4–17.6，`ITER_TILER_ACTIVE` 约 5.8 对 4.0；片元 warp 多约 15%（`FRAG_SHADER_THREADS` 53 对 45.5，每 warp 的核心时间只多约 5%）；`L2_RD_MSG_IN_STALL` 已和原厂一样，写侧 `L2_WR_MSG_IN_STALL` 约 5.9 对 4.7。降指令数（CVT）对 `GPU_ACTIVE` 基本没用（2.66、本节 14）。
18. **HSR 预处理重测**（chain202，exp165，两轮）：回归 `hsr=2` 36/0。`GPU_ACTIVE` 默认 34.74 / 35.07，`hsr=1` 34.79 / 34.67，`hsr=2` 34.73 / 35.16，原厂 30.70 / 30.97，仍然中性。开 HSR 后预处理图元 0.137（原厂 0.121），但预处理 quad 多（`FRAG_QUADS_RAST` 70.6 → 98.3，原厂 72.4；`FRAG_QUADS_HSR_BUF_EZS_UPDATE` 22.6 对 6.6；`FRAG_WARPS_PRE_PASS` 2.42 对 0.45），`FRAG_PRIMITIVES_HSR_DISABLED` 0.100 对 0.009，主通道被卡 99.8 对 18.0；着色线程只少 3%（52.9 → 51.4）。原厂对 discard + 写深度的 draw 设 `hsr_can_be_culled=1`、kill 为 WEAK_EARLY（`c128/v-disc` DCD2 `0x5f001000`、DCD0 `0x0491103a`），我们是 0 和 FORCE_EARLY。`h2` 那张截图偏暗（2.8 MB），标题动画里两种驱动都有这种帧（原厂 `v1` 3.6 MB）。
19. **HSR 接近原厂的配置**（chain204 / 207，两轮）：`hsr=1 hsr.pass=2 hsr.discard=1`（只给带颜色和深度的 pass 开预处理，discard 但不写内存的 draw 可被剔除）时预处理图元 0.120 / 0.121，和原厂 0.119 / 0.120 对上，`HSR_DISABLED` 0.018 对 0.010。`GPU_ACTIVE`：chain204 默认 34.78 / 35.30，d 34.65 / 34.67；chain207 默认 34.51 / 35.04，d 35.18 / 34.95，在 ±1% 波动内。预处理里跑 shader 的 warp 一直是 2.4（原厂 0.45），主通道被卡 77–81（原厂 18–19）。新开关 `PANVK_G2_HSR_DISCARD` 位 1（`4d48ba5`，HSR 更新为 LATE 的 draw 不在预处理里遮挡）不降这个数（2.39 对 2.44），所以那些 warp 不是 discard draw 带来的，来源没查到。回归 `hsr.discard=3` 36/0，画面正常。HSR 保持默认关。
20. **`PAN_G2_AFBC_R32` 默认改 5**（`08cfb24`，exp167）。chain206（TOTK，两轮）：7 为 34.94 / 34.93，0 为 36.18 / 35.70，5 为 34.76 / 34.63；收益全在位 0（R32F 400×224 目标）。chain205（LOR，每帧）：7 为 14.74 / 14.82，5 为 14.71 / 14.68，6 为 14.59 / 14.65，4 为 14.67 / 14.72；LOR 上的代价来自位 0（`COMPUTE_ACTIVE` +8%），位 1 没有影响。TOTK 是 GPU 受限的，保留位 0。chain208（exp167 默认）：回归 36/0，TOTK 34.77，截图正常，装进 LOR 槽（exp165 备份为 `lor-exp165.so`），LOR 60 fps。
21. **非片元时间**（c207）：`GPU_ITER_ACTIVE − ITER_FRAG_ACTIVE`（有 tiler / compute 迭代器在跑而片元没在跑）我们 6.9、原厂 5.1，约占总差距的 44%；只有 MCU 在跑的时间我们反而少 0.8。`ITER_TILER_ACTIVE` 5.8 对 4.0，`PRIMASSY_POS_SHADER_WAIT` 3.1 对 2.4，`COMPUTE_ACTIVE` 35.2 对 29.5。`ATTR_ISSUE` 9.4 对 3.0、`LS_MEM_READ_SHORT` 9.4 对 4.6（同步变化，像是没进 FAU 的 UBO 读），`LS_MEM_WRITE_FULL` 1.80 对 0.64，`EXEC_INSTR_NARROW` 0.9 对 7.2。顶点 UBO 预载（`UBO_PUSH` 位 1，chain191）把 `ATTR_ISSUE` 从 11.3 降到 9.5、tiler −0.28，`GPU_ACTIVE` 没动。原厂开四路 CS 接口（`CSHWIF3` 常开），我们三路。
22. **全目标 CRC 重测**（chain209，exp167，两轮）：回归 `afbc.crc=1 crc.intersect=1 crc.bpp=8` 36/0。`GPU_ACTIVE` 默认 35.00 / 34.59，c（`afbc.crc + crc.intersect`）34.89 / 34.52，k（再加 `crc.bpp=8`）35.33 / 34.91，原厂 30.75 / 30.46；跳过的 tile 0.026（原厂 0.060），`L2_WR_MSG_IN_STALL` 5.8 → 5.5。仍在波动内，保持关。
23. **设备上只编译的 shaderdb 扫描**（chain210，exp167，`sgtotk/c210/fsweep.txt`）：123 个片元模块里 `ls` 最多的 `150da408`（1983，spill 928:895）、`4e4aace3`（698）、`6206d0fd`、`2ad53eca` 在标题场景基本不执行（2.68 §2 的 fsprof）；热点里 `c4c0d3cf` 82、`522a3d75` 43。顶点模块用 `FSRUN_VS` 编译，107 个里只有 9 个成功（其余管线建不出来），顶点侧的 UBO 读没量到。
24. 验证范围：`UBO_PUSH` 位 2 在 LOR 上是空测（LOR 没有读 UBO 的写内存 shader），TOTK 只看了标题画面和单 draw 的 fsrun hash；回归里没有确认出现 `writes=1 promoted>0` 的 shader。
25. **游戏内的 shader 统计**（`7763ea9`、`44d2379`、后续提交，都只用于测量，默认关）：`PANVK_G2_DUMP_SPV=1` 的 `map.txt` 每行加编译统计（`i`、`ls`、`t`、`v`、`u`、spill、`fau=` 总 FAU 槽、`promo=` 提升的段数:字数）；`PANVK_G2_DUMP_VS_LS=<n>`（诊断模式下）导出 ls ≥ n 的顶点 shader NIR，文件名带模块名；`PANVK_G2_VS_PROFILE=<秒>` 在 CPU 侧按顶点二进制记 draw、顶点×实例、indirect draw 数，追加到 `Download/panvk-fsprof/vs-<pid>.txt`。顶点 shader 是统一 IDVS 程序，`stats_idvs_varying` 恒为 0 是正常的。
26. **顶点侧不是 `ATTR_ISSUE` 的来源**（chain211–214，`sgtotk/c211`–`c214`）：每帧约 295 个 draw、99 万个索引顶点，没有 indirect。按“静态 ls × 顶点数”排，`0cce4b8d`（模块 `6d3dd850`，395 条，ls 51，每帧 20 万顶点）占 38%，`45182217` 和 `8b9fe75f`（2672 / 2258 条，每帧各约 2 万顶点）合占 35%。`6d3dd850` 的 NIR 回放：常量 UBO 都已进 FAU（`promo=9:50`），剩下 9 个 `load_ubo` 是动态偏移（地址查找表的二分）或资源表 62 的描述符字，在很少走到的报错分支里；4 个原子加也在那个分支里。之前直方图里大量的 `LOAD.i8` / `STORE.i8` 是 IR 打印后面错解码的反汇编段，只数最终 IR 时总数与编译器的 2622 条一致。
27. **`PANVK_G2_PROMO_IMM`**（默认 8，进编译缓存 key）：驱动提升留给编译器立即数的 FAU 槽数。chain214 里热片元 shader `c4c0d3cf` / `522a3d75` 提升 102 / 98 字，正好是 8 槽预留下的预算。chain215（exp172，回归 `promo.imm=0` 36/0，两轮）：`imm=0` 时 `522a3d75` ls 52 → 43，`c4c0d3cf` 只多 1 字；每三角形 `ATTR_ISSUE` 9.39 → 8.70、`LS_MEM_READ_SHORT` 9.44 → 8.74（都 −7.5%），但 `GPU_ACTIVE` 34.92 / 34.80 → 35.12 / 35.08（+0.7%），CVT +1%，tiler +2%；原厂 30.77 / 30.76。剩下的 UBO 读不是瓶颈，保持 8。`PAN_G2_UBO_PUSH` 位 3（超预算时按使用次数保留，exp173）写了但没有上机测，默认不开。
28. **差距仍在指令量**：chain215 默认每三角形 `EXEC_ISSUE_SLOT_ANY` 501 对原厂 341，`EXEC_INSTR_CVT` 90 对 39，`COMPUTE_ACTIVE` 35.3 对 29.4。`c4c0d3cf` 现在 1994 条（原厂 1184，见 2.65 §3 的直方图），`522a3d75` 1067 条（原厂 643）。
29. **`PAN_G2_KBITS` 位 1**（`9fbf1c9`，默认 0，值 3 = 位 0 + 位 1）：`(y + C) >> c` 在 `y` 的低 c 位已知时把常量对齐到 `C - ((y 的低位 + C) & mask)`，对任何输入严格等价；同一 vec4 行的四次 UBO 访问（`(i << 6) + 720 / 724 / 728 / 732`）因此共用一次行地址计算。与原厂对比（chain216 导出的 `c4c0d3cf` NIR，`dis/fs48-*.txt`）：多出的主要是移位 +209、`IADD_IMM`/`MOV_IMM` +183、`MOV` +117、分支 +67、`U16_TO_U32` +51，浮点基本持平。主机回放：`c4c0d3cf` 1994 → 1868（位 0）→ 1764（值 3）；chain214 / 216 导出的 66 个 shader 合计 84 652 → 83 049 → 81 596（−1.9% / −3.6%），没有一个变多，几个顶点 shader 减半（`70ce26fa` 957 → 432）。chain217（exp174，回归 `kbits=3` 36/0，dmesg 0，两轮）：每三角形 `GPU_ACTIVE` 默认 35.31 / 34.84，`kbits=3` 34.60 / 35.17；`EXEC_ISSUE_SLOT_ANY` 505 / 501 对 497 / 505，在波动内，截图正常。少掉的指令基本不在执行到的路径上，保持关。工具：`tools/work/ophist.py`（最终 IR 直方图）、`kbrep.sh` / `kbsweep.sh`（WSL 里按 KBITS 值批量回放；`wsl -- bash -c '...'` 会吃掉 `$变量`，要写成脚本文件）。
30. **原厂少着色的约 7 个 quad 都是深度预载 warp**（codex astra4 报告 `tools/work/astra4/report.md`，用 chain207 / 218 / 221 复核）。开 HSR（`hsr=1 hsr.pass=2 hsr.discard=1`）后我们的主 pass warp 已低于原厂（每三角形 10.5 对 11.0），多出的是 prepass warp 2.4 对 0.45。把深度预载改成 `INTERSECT`（`zs.preload=2`）后 prepass warp 降到 0.14，所以那 2.3 个 warp 就是深度预载 frame shader。不开 HSR 时这部分算在主 pass 里：默认每三角形 13.1 个 warp，减去 2.3 约等于原厂的 11.0。
31. **HSR + `zs.preload=2` 是错的，不能用**（chain218 p / chain223）。这是唯一让计数器落到原厂水平的配置：`GPU_ACTIVE` 30.8 / 30.2，`ITER_FRAG_ACTIVE` 17.6 / 17.2。但 `vulkan_unatt` mode 1–4 的深度或颜色有坏像素，只开 HSR 的对照组全部通过。HSR 打开时深度必须在 prepass 里载入。标题画面截图判断不了：z2（计数器和 h 相同）也是黑背景，那是标题动画的暗帧。
32. **`PANVK_G2_ZS_PRE_HSR` 位 0**（`048f6af`，默认 0）：深度预载 DCD 改成 HSR 可被剔除、late 更新、z_write_or_stencil，照抄 `vulkan_unatt` 抓帧里原厂的设置（chain220）。这份原厂 DCD 所在 FBD 的 `HSR Prepass Enable` 是 false，不能说明原厂开 HSR 时的做法。chain221（exp176，两轮）：开 HSR 时 prepass warp 2.42 → 2.40，`GPU_ACTIVE` 不变，没有验证这些位真的写进了 DCD。提交说明把机制写成了事实，以这里为准。前一个提交 `d647c77`：`z_write_or_stencil` 挪到 `hsr_can_be_culled` 之前赋值（原来读到 0），只影响开 HSR 的绘制；endpass 日志加了 `zl/sl/zst/sst/zf/sf/area`。
33. **合成用例里原厂的深度预载成本和我们一样**（chain222，`vulkan_unatt` 1024² mode 1，`UNATT_BENCH=2`）。按三角形归一：warp 3377 对 3441，GPU_ACTIVE 4167 对 4304。按 fragment job 归一会得出原厂少 1/3 的错误结论，因为原厂每个 pass 拆成更多 job（TOTK 里 242k 对 122k）。原厂同样用 `Pre Frame 0: Prepass Intersect` 的 shader 载入 D32 深度，shader 约 4 条指令，我们约 10 条。
34. **TOTK 的深度预载量**（chain219，exp175 诊断，108 帧）：每帧 83 个 pass，其中 14.5 个载入深度（D32，`zf=272`），共 8.5 Mpx。其中 1.9 Mpx 的 pass 根本不用深度（`zsused=0`，`UNUSED_ATT` 位 1 能去掉，2.64 测过 `UNUSED_ATT=7` −0.7%）。按 `zimg` 看，约 2.2 Mpx 的 pass 和前一个 pass 用同一张深度图，中间只有屏障，可以考虑合并 pass，但这块牵涉屏障和写回，没做。原厂和我们驱动下游戏走的路径相同：都是经典 render pass、“color targets a pass doesn't draw into left out”，扩展数 9 对 8。
35. **原厂 TOTK 抓帧还没成功**。外部 `memsnap` 读 `/proc/<pid>/mem` 拿不到 kbase 映射（chain224，974 个映射全是 0），已删。进程内的办法：`tools/vsnap/vsnapdrv` 做成假驱动，导出 `HMI`，把 `open()` 转给 `/vendor/lib64/hw/vulkan.mali.so`。TOTK 通过它正常跑原厂驱动（chain225），快照线程 70 s 开始写。但第一次写到外部存储太慢，被关游戏打断；第二次写到 `/data/data/<app>/files/vsnap`，写了 21 个映射后卡住，400 s 没有进展。可能是整段读到某个没有 CPU 页的映射时阻塞了。下一步：只抓大小 0x11000 的 ring 映射（原厂 ring 是 64 KiB 加 4 KiB），再按 ring 里引用的地址抓相应区域，或者每个映射先用 `mincore` / MEM_QUERY 的 flags 过滤。`tools/vsnap/build-android.sh` 编出的 Android 版 `csdecode` 能在平板上直接解码（vcap220 验证过），不用把快照拷回电脑。
36. **原厂 TOTK 抓帧拿到了，但描述符大多不可信**（chain226，`ad51953`）。`vsnapdrv` 改用 `write()` 从映射直接写文件（内核对读不到的页返回 EFAULT），不再装 SIGSEGV 处理；之前卡住，很可能是游戏自己线程的 fault 落进了这个进程级处理函数。这次写完 1503 个映射、1.3 GB，其中约 21 万页读不到、写成 0，用时约 76 s。片元命令环 `0x5ff7bb9000` 解出 348 个 `RUN_FRAGMENT2`，约 1.5–4 帧，pass 尺寸顺序和我们的 endpass 日志能对上。问题在于：FBD 的值大多来自命令缓冲和描述符内存，这些内存每帧重录、复用，旧条目读到的是后来写进去的内容（tiler 上下文写着 8×8、570×105，指针像浮点数）；全 0 的寄存器又会解成 `Never / D16 / 无 DBD`。所以“原厂 1600×896 的 pass 不带深度”不能当结论。能确认的只有：原厂带深度的 pass 同样用 `Pre Frame 0: Prepass Intersect` 预载 D32，大多不开 HSR。`csdecode` 加了 `CSDECODE_NO_SRT=1`（跳过资源表），单个 RUN 出错只跳过这个 RUN。原厂和我们驱动下游戏日志的差别只有 dynamic vertex input（原厂开，我们排除）和内存类型，渲染路径相同。若要再抓：先 `write()` 进 memfd 再落盘，把拷贝时间压到 1 s 左右；先抓命令环和小映射；只解码写指针前约 83 个片元 job。平板上只留了 `vsnap226/keep`（解码文本 gz、maps）。
37. **`PANVK_G2_UNUSED_ATT` 位 4**（`2ce49e1`，默认 0）：深度比较为 ALWAYS / NEVER、两面模板都是 ALWAYS 的测试不算读深度，配合位 1 跳过深度预载；endpass 日志加了 `zsread`。chain227（exp177）一次也没命中：1600×896 上载入深度的 pass 都是真比较（每帧 `read=1` 2.0 个干净的、1.5 个写深度的，占 8.55 Mpx 中的 5.0）；能跳过的 `nopre=1` 都是位 1 本来就覆盖的 `used=0`。提交说明里“原厂对应 pass 没挂深度”出自上一条不可信的数据，以这里为准。顺带重测位 1：`UNUSED_ATT=18`（相当于 2）每三角形 quad −2.8、warp −0.7；`=19`（相当于 3）quad −3.7、warp −1.0；`GPU_ACTIVE` 变化 0.1–0.25，在两轮之间 0.4–0.5 的波动内。dmesg 0，截图正常。
38. **深度预载不是 TOTK 时间差距的主因**。chain218 的 p（HSR + `zs.preload=2`）快到 30.2–30.8，但它的 `FRAG_WARPS` 和默认一样（13.0 对 13.2），省下的是指令：`EXEC_ISSUE_SLOT_ANY` 501 → 431–439，`EXEC_INSTR_FMA` 90 → 74，同时 `FRAG_PRIMITIVES_HSR_CULLED` 0.013 → 0.114。也就是 prepass 里没有深度，HSR 错误剔掉了整块要着色的图元，画面也确实错（§31）。按 chain227 的比例，原厂少着色的 7 个 quad 最多值 4.0 差距中的约 0.6。§30 把 prepass warp 当成时间差距的来源，说重了。主线回到指令量：每三角形 501 对原厂 341（§28）。
39. **现在的差距全在迭代器里**（chain227 b 对 chain215 原厂，每三角形）：`GPU_ACTIVE` 34.6 对 30.8，`GPU_ITER_ACTIVE` 27.6 对 22.7，没有迭代器在跑的时间 7.0 对 8.0（我们反而少）；`ITER_FRAG_ACTIVE` 20.6 对 17.7。`EXEC_CORE_ACTIVE` 250 对 197，发射 502 对 341，`EXEC_CORE_OCCUPANCY_75` 65.6 对 30.0。`CSHWIF0/1/2_WAIT_BLOCKED` 8.8 / 3.9 / 6.1 对 1.3 / 0.35 / 1.9，原厂还开了第 4 路（`CSHWIF3_ENABLED` 21.8 对 0）；因为非迭代器时间不比原厂多，这些等待目前看是和执行重叠的。
40. **2.59 里实际开销最大的 `06684f3b`（模块 `1ae1c032`，发射指令的 16.5%）对原厂代码**：原厂代码在 `sgfs3/run-1ae1c032/kick-6-map-37.bin` 开头，285 字（`tools/work/vlong.py` 按 128 字节对齐找带 BLEND/ATEST 的长段，`va_v15_isa` 能解 282 字）。游戏里我们 418 条（c210 `map.txt`：`ls=5`、`fau=26`、`promo=12:45`），原厂 284 条。主机回放（`dis/cur167/fs-109-bin4096.txt`，没做 UBO 预载，435 条）按操作码对（`work/lor-if104/cmp-1ae1c032.py`）：浮点 FMA/FMUL/FADD 合计 245 对 215，基本持平；多出的是 `LD_PKA` 27（游戏里已降到 5）、MOV +16、`IADD_IMM` +15、`BRANCHZ` +10、`LSHIFT_AND` +9、`U16_TO_U32` +8、`S32_TO_F32` +8、`FRCP` +8、`TEX_SINGLE` 8 对 2（原厂 3 条 `TEX_DUAL`、`LD_VAR_IMM` 直接给纹理坐标），以及 cube 面选择（`CUBEFACE1/2`、`CUBE_SSEL/TSEL` 我们 4 条，原厂 0）。整数和转换这一块（`textureSize` 的描述符读和转换、地址计算）就是 2.69 §28 里 CVT 90 对 39 的来源之一；`PAN_G2_TEX_SIZE_FAU`（默认 0）覆盖其中一部分，chain152 合开 CVT −23% 时 `GPU_ACTIVE` 只降约 1.5%。按计数器算这条线的上限很低：整帧纹理消息已和原厂接近（`TEX_MSGO_NUM_MSG` 74.6 对 71.2），`TEX_DUAL` 和 cube 两项只占这个 shader 约 7 条、整帧发射约 0.3%，不做。多发射的指令几乎全在 CVT 单元（每三角形 CVT +51、FMA +10），chain152 按 CVT −23% 只换来约 −1.5% 的价算，CVT 全部追平也只值 3–4%。
41. **迭代器分项**（chain227 b1 / b2 对 chain215 v1 / v2，每三角形）：`ITER_FRAG_ACTIVE` 20.8 / 20.5 对 17.6 / 17.7，`ITER_TILER_ACTIVE` 5.92 / 5.80 对 4.01 / 4.00，`ITER_COMP_ACTIVE` 3.24 / 3.19 对 4.15 / 4.10。三个迭代器之和减 `GPU_ITER_ACTIVE`（重叠部分）我们 2.2、原厂 3.1：原厂的 tiler / compute 和片元重叠得更多，`CSHWIF` 的等待可能确实在串行化队列。`PRIMASSY_POS_SHADER_WAIT` 3.15 对 2.43，位置 shader 线程数相同（`POS_SHADER_WARPS` 0.121）。顶点 shader 溢出不是原因：c227 的 `dvsstat` 里带 TLS 的顶点 shader 只占 draw 的 4%、顶点数约 1.3%；c216 `map.txt` 里溢出多的顶点模块（`a116366c` 259:485 等）在标题场景几乎不画。
42. **单独都在波动内的开关叠起来**（chain228，exp177，`sgtotk/c228`，412.8 MHz、DDR 2750，ABBA 交替 8 对）：s = `afbc.crc=1` + `crc.intersect=1` + `unused.att=19` + `tex.size.fau=1` + `isel=262143`。每三角形 `GPU_ACTIVE` 8 对全部是 s 低：b 34.97 / 34.34 / 34.56 / 37.21 / 34.82 / 34.58 / 34.87 / 34.96，s 34.18 / 33.96 / 34.16 / 34.58 / 33.95 / 32.67 / 33.98 / 34.33；成对差的中位数 −2.4%，去掉 b4、s6 两个离群轮约 −1.9%。`FRAG_WARPS` 13.3 → 12.3（深度预载少了），`EXEC_INSTR_CVT` 90 → 79，发射 503 → 478，`FRAG_TRANS_ELIM` 0 → 0.026，`ITER_TILER_ACTIVE` 不变。**`LS_MEM_WRITE_FULL` 1.8 → 4.0**，编译开关让溢出变多（chain152 四项合开也是 3.4 → 5.1）。ws、s2 两张截图是只有菜单没有背景的黑底，文件大小（约 496 KB）和原厂的 c206 / c215 `dark-v1` 一样，是标题画面本身的状态，不是画错。dmesg 0，还原已核。
43. **拆开**（chain229，exp177，`sgtotk/c229`）：r = `afbc.crc=1` + `crc.intersect=1` + `unused.att=3`（运行时），c = `tex.size.fau=1` + `isel=262143`（编译）。8 进程负载下 `vulkan_unatt` 模式 0–8 各 4 次全 0 失败，诊断里 420 个 pass 有 80 个 `zsnostore`、60 个 `zsnopre`（路径确实走到）；带 r 回归 36/0。TOTK 4 轮轮换，每三角形 `GPU_ACTIVE`：b 34.18 / 34.83 / 34.78 / 35.20，r 34.39 / 34.61 / 33.90 / 34.69（平均 −1.0%），c 34.48 / 35.00 / 34.47 / 34.42（约 −0.4%）。`FRAG_WARPS` 的下降全在 r（13.4 → 12.3），CVT 和发射的下降全在 c（CVT 90 → 81，发射 504 → 483）；**`LS_MEM_WRITE_FULL` 1.8 → 4.0 全在 c**。主机回放（`replay-iselsp.txt`，157 个片元 shader）里 `isel=262143` 的溢出几乎不变（1488 → 1490），回放语料几乎全是片元 shader（只有一个顶点 shader），而 `isel` 也作用于顶点 shader，所以多出的写来源未知。
44. **两个编译开关分开**（chain230，exp177，`sgtotk/c230`，两轮轮换）：每三角形 `GPU_ACTIVE` b 34.91 / 34.25，t（`tex.size.fau=1`）34.64 / 34.76，i（`isel=262143`）34.97 / 34.88，都在波动内。t 把 `ATTR_ISSUE` 9.4 → 7.9、`LS_MEM_READ_SHORT` 9.4 → 7.9、CVT −3；**LS 写翻倍全在 i**（1.8 → 4.1），i 的 CVT −5、发射 −7 换不来时间。`isel` 255 以上的位不再考虑；`tex.size.fau` 保持关（无可测收益）。`map.txt` 只在 `pan_shader_compile` 真正编译时写（`panvk_vX_shader.c` 的 `PANVK_G2_DUMP_SPV` 段），这次 shader 全部命中缓存，没拿到游戏内的编译统计；要拿需先让缓存失效（换构建或改编译 key）。
45. **LOR 上的运行时三项**（同链，`LOR_DDR=1`，ABBA）：每帧 `GPU_ACTIVE` lb1 / lr1 / lr2 / lb2 = 5336 / 5259 / 5241 / 5377 M（r 平均 −2.0%），`FRAG_TRANS_ELIM` 0 → 0.11 / 三角形，`BEATS_WR_TIB` 47.6 → 45.5，`L2_EXT_WRITE_BEATS` 27.5 → 26.4；60 fps 不变，dmesg 0。
46. **默认值改动**（exp178）：`PANVK_G2_AFBC_CRC` 默认 1、`PANVK_G2_CRC_INTERSECT` 默认 1、`PANVK_G2_UNUSED_ATT` 默认 3（位 4 在 TOTK 没命中，不开）。依据：chain228 叠加 8 对全低、chain229 负载下 0 失败和回归 36/0、TOTK r 约 −1%、LOR −2%。
47. **exp178 确认**（chain231，`sgtotk/c231`）：默认值下 8 进程负载 `vulkan_unatt` 模式 0–8 各 4 次 0 失败（80 个 `zsnostore`、60 个 `zsnopre` 命中），回归 36/0。TOTK ABBA 每三角形 `GPU_ACTIVE` exp177 34.79 / 34.85，exp178 34.68 / 34.01（约 −1.2%），`FRAG_TRANS_ELIM` 0.027、`FRAG_WARPS` 13.4 → 12.3。LOR（`LOR_DDR=1`）每帧 `GPU_ACTIVE` 45.96（c230 默认 46.64），60 fps，画面正常。**exp178 已装进 LOR 驱动槽**，之前的库备份为 `lor-pre178.so`。dmesg 0。平板删了 exp165 / 167 / 174 / 176 和 c228–c231 的截图。
48. **tiler 的“回退”是测量条件，不是驱动变慢**：按各链默认轮排，c151–c155（DDR 顶档）`ITER_TILER_ACTIVE` 4.9–5.0、`PRIMASSY_POS_SHADER_WAIT` 2.4、`GPU_ACTIVE` 29.5–30.3；c156 起锁 DDR 2750，变成 5.8–6.4 / 3.1–3.3 / 34–41。原厂两档按同样比例变：DDR 顶档（`a412v1/2`）tiler 3.36、`GPU_ACTIVE` 25.0；锁 2750（c155 `dv`）4.0 / 29.8。所以两边对带宽一样敏感，tiler 差距在两档都在（顶档 5.0 对 3.36）；DDR 顶档下整帧比值反而更大（c151 时 30.3 对 25.0，1.21 倍）。跳过热点片元 shader（2.59 的 k*，DDR 顶档）tiler 不变，那一档下不是核心争用。chain191 把 tiler 降了 0.28 而 `GPU_ACTIVE` 没动，tiler 不是优先方向。后续对比都要注明 DDR 档位。
49. **CRC 默认开的正确性复核（读代码）**：写 AFBC 图像的拷贝一律走图形管线（`copy_to_image_use_gfx_pipeline`），渲染本身会更新 CRC；compute 拷贝写到 CRC 区域会显式 `cmd_invalidate_crc`；带 STORAGE、HOST_TRANSFER、深度、多层、MUTABLE_FORMAT 的图像不开 CRC（`panvk_should_checksum`）；外部获取和 PREINITIALIZED 的屏障会失效 CRC。没找到漏掉失效的写路径。
50. **exp178 后片元差距拆开**（c231 n1 / n2 对 c215 v1 / v2，DDR 2750，每三角形）：`FRAG_SHADER_THREADS` 49.5 / 48.6 对 45.9 / 46.4（+6%），`ITER_FRAG_ACTIVE` 每线程 0.412 / 0.412 对 0.384 / 0.382（+8%），`FRAG_WARPS` 12.4 / 12.2 对 11.5 / 11.6。每线程发射 10.1 对 7.4 条（+37%）、时间 +8%，说明每线程有一大块固定成本，不能推出指令便宜。按 chain152 `al` 的价（−44 发射槽换 `ITER_FRAG_ACTIVE` −0.6）算，多出的约 156 个发射槽约值 2.1，占片元差距 2.55 的大部分；预载线程每个约 0.1（平均 0.41），线程数 +6% 高估了它的份额，剩下约 0.73 个 warp 的预载最多值 0.3。`ZS_PRELOAD` 实际默认已是 1（`PREPASS_INTERSECT`，和原厂一样；代码注释里的 “default 0” 过时）。chain218 p 不能当方向：它把 `BEATS_RD_TEX` 38.7 → 15.7、`BEATS_WR_TIB` 16.3 → 7.3、L2 读写都减半，是少画了内容（错误剔除），不是同样的工作做得更省。结论：剩下的差距主要是 shader 执行，方向回到编译器。2.59 的跳过数据里实际执行 CVT 最多的是 `7a11f887`（`eee75a23`，跳过后 CVT −15 / 三角形，其次各约 −7 的 `06684f3b`、`08eaafce`、`7d5010c1`、`9160acde`）。
51. **`PAN_G2_UNIFORM_IF=16` 没用**（chain232，exp178，`sgtotk/c232`）。主机回放测不了这个开关：导出的 NIR 是在 `pan_nir_keep_uniform_ifs` / peephole select 之后存的，8 / 16 / 32 两个语料都 0 变化（`replay-uif.sh`）。上机 TOTK 4 对，每三角形 `GPU_ACTIVE` b 34.09 / 35.35 / 33.98 / 34.20，u 34.48 / 33.80 / 34.47 / 34.74，CVT 87.9 → 86.1，基本不动；LOR（`LOR_DDR=1`）每帧 46.08 / 46.07 对 45.68 / 46.05。保持 8。
52. **同日原厂基线**（同链 v1）：每三角形 `GPU_ACTIVE` 30.09、`ITER_FRAG_ACTIVE` 17.43、发射 337、CVT 38.6；我们 exp178 四轮平均 34.41，**1.14 倍**。不靠编译器的方向（预载、CRC、tiler、HSR、命令流等待）到这里都已量过，单项都在 1% 以下；剩下的主要是 shader 代码质量（发射 494 对 337、CVT 88 对 39），要逐个热点 shader 对着原厂代码改编译器（2.65 §3、2.69 §29、§40 的差异清单），属于较大的工作量。
53. **现在的二进制要重新导出**（`chain-totk-prof.sh exp178`，`sgtotk/prof178`）：2.59 和 §40 用的 `prof/panvk-bin`、`sgtotk/nir` 都是 12-11 的，那时片元 shader 的 UBO 读还没推进 FAU（`06684f3b` 里 27 条 `LD_PKA`）；现在同一模块编出来是 `26f8f8d4`（108 个 FAU 字）。主机 `replay_nir` 不跑 panvk 的 UBO 推送，回放里的 `LD_PKA` 都要扣掉。按样本 × 静态条数排：`3a73c962` 21%、`7d5010c1` 14%、`8cdfc5b6`（`eee75a23`）12%、`26f8f8d4` 9.5%。
54. **`PAN_G2_TEX_SIZE_FAU` 之前基本没生效**（`697c356`，exp180）：`pan_nir_load_va_tex_size()` 现在用 `ine_pan` 判空描述符，匹配器只认 `ine` / `ieq`，§44 的 t 只拿到很少几个。修好后（另认 `bcsel_pan`、`i2f32`），新加位 1：尺寸乘常数和它们的倒数也由 CPU 在记录 draw 时算（原厂也是从 FAU 读算好的倒数）。回放：`06684f3b` 435 → 401 → 388 条；TOTK 语料 64500 → 63782，29 个 shader 变化；LOR 18 个；失败数不变。chain233（exp180，412.8 MHz、DDR 2750，四对交替）：回归 36/36；每三角形发射槽 494.8 → 486.9（−1.6%）、CVT −2.7%、SFU −11%、`ATTR_ISSUE` 9.4 → 7.9，但 `GPU_ACTIVE` b 34.12 / 34.17 / 34.50 / 34.23，t 34.03 / 34.34 / 34.47 / 34.27，没有变化；LOR 每帧 45.76 / 45.99 对 46.09 / 45.76。同日原厂 30.45（1.125 倍）。保持默认 0。
55. **`PAN_G2_EMPTY_IF`**（`8230730`，exp181，默认 0）：`eee75a23` 的 12 个保留成分支的 uniform if，GCM 值编号把各分支里相同的计算合并到前面，if 里只剩二选一，每处 2 个分支加 4 个 `MOV`。GCM 之后把变空的 if 取消 dont_flatten 再拍平：回放 387 → 329 条（CVT 191 → 136，`BRANCHZ` 23 → 1）；再开 `ISEL` 位 17（min3 / max3，`ISEL=131327`）313 条，原厂 264。TOTK 语料只改这一个 shader，LOR 改 2 个。
56. **热点 shader 里的 `MOV`**（`tools/work/movsrc.py`，按样本加权）：约占指令 12%。分支两边写常数的 `MOV_IMM` 3.6%，凑纹理取样连续寄存器的 2.6%（`TEX_SINGLE` / `TEX_FETCH`），凑 `BLEND` 寄存器的 1.4%，开头保存预载寄存器的 1.2%。原厂的 `TEX_FETCH` 也是读写分开（`staging_register_write_index`），我们的编码已经支持，差别在寄存器分配。
57. **chain234**（exp181，`sgtotk/c234`）：s = `tex.size.fau=3` + `empty.if=1` + `isel=131327`（加 min3 / max3）。回归 36/0。每三角形发射 504 → 473（−6%）、CVT 89 → 80、`ITER_FRAG_ACTIVE` 20.5 → 19.9，`GPU_ACTIVE` b 34.93 / 34.77 / 34.59 / 34.52，s 34.75 / 34.59，不变（s3 只采到 1 份计数，s4 没采到，都不算）。`GPU_ITER_ACTIVE` 少 0.6，但没有迭代器在跑的时间多了 0.5（`CSHWIF0_WAIT_BLOCKED` 8.5 → 9.2）。LOR 每帧 45.98 / 46.02 对 45.77 / 45.74。`LS_MEM_WRITE_FULL` 没有变多（1.83）。
58. **按三角形归一把差距放大了**。同一锁频（412.8 MHz、DDR 2750）下原厂 TOTK 标题画面也是 25.6 fps（chain232 / 233 的 v1），两边都没跑满：每秒 `GPU_ACTIVE` 占时钟的 68.8–69.7%（我们）对 64.2–65.5%（原厂），按帧比是 **1.066 倍**。原厂每秒的三角形多 8%（885 万对 820 万）、光栅化 quad 多 15%、`FRAG_PRIMITIVES_OUT` 多 50%、compute warp 多 8%，着色的片元线程一样（每秒约 40.5 万）。所以每三角形的 1.14 倍里约一半是分母不同。按时钟占比拆：片元迭代器 41% 对 37.6%，**tiler 迭代器 11.9% 对 8.6%**（我们三角形更少还多花 40%），compute 6.5% 对 8.7%。**更正（同一天稍后）**：每秒占比会跟着帧率变（各轮 24.4–25.9 fps），要再除以帧率。按每帧算（chain236 b1–b4 对 v1，游戏日志里窗口内 `skipped` 都是 0）：`GPU_ACTIVE` 1132 万对 1053 万周期，**1.075 倍**；每帧三角形 32.9 万对 34.1 万（+3.7%），`PRIM_VISIBLE` 4.95 万对 5.34 万（+8%），来源没查清。tiler 加 compute 两个迭代器每帧 299 万对 281 万，只差 6%，所以“tiler 多 40%”大半是两边把顶点工作记在不同的迭代器下。同一驱动的 A/B 用每三角形或每帧，不用每秒。
59. **tiler 一侧的三个新开关**（exp182–184，默认都不变）：
   - `PANVK_G2_HIER_MASK`：通用选择为 0 时写这个 tiler hierarchy mask。原厂 TOTK 实际尺寸的 pass 都写 0xAC（172），我们一直写 0。
   - `PAN_G2_FAU_SLOTS`（64–128）：v15 指令能寻址 128 个 64 位 uniform 槽（2 位页 + 5 位下标），FAU 指针计数 8 位；我们停在 64。原厂抓帧里有 65、128、192。exp178 有 32 个 shader（14 个顶点）用满 64 个，剩下的 UBO 读走 `LD_PKA`。`PAN_MAX_PUSH` 改为 256（数组大小），`PANVK_G2_MAX_PROMO_RUNS` 48 → 96。
   - `PAN_G2_CBUF_ADDR`：TOTK 顶点 shader 按字读常量缓冲，每个字一串 `o = B + k; (min(o >> 4, 0xfff) << 4) + (((o >> 2) & 3) << 2)`（B 是下标 × 48 + 16），8 条整数指令一次 `LD_PKA`。B 的低 4 位已知是 0 时把分量位折成常数、把 `>> 4` 的加数取整到 16，同一 vec4 的字只差常数，再跑一次 UBO 向量化。放在 `bifrost_compile_shader_nir()` 开头（驱动 UBO 推送之后，回放能测）。回放：c214 顶点 54 个里 8 个变小，总量 −4%，蒙皮类 957 → 348、572 → 224；TOTK 片元 7 个变小（−2.9%）；LOR 4579 个不变；没有变大，失败数不变。另外三个大顶点 shader（`45182217`、`8b9fe75f`、`59bee4f3`）的 UBO 读在逐顶点的二分查找循环里（翻译层模拟全局内存查地址表），这个改写管不到。
   - `replay_nir` 能读 `PAN_MAX_PUSH` 改大之前的转储（按旧的 `pan_fau_layout` 大小拆开再拷）。
60. **三个开关上机都没用**（`sgtotk/c235`、`c236`，exp184，412.8 MHz、DDR 2750，`analysis/busy.py` 按时钟占比）：
   - `PAN_G2_FAU_SLOTS=128`：chain235 第一轮 TOTK 就 GPU 缺页（VA 0x3040，CS FAULT，dmesg 7 行），0 fps，链停下并还原。像是从 64 号以后的槽读到 0 当资源句柄。`va_validate.c` 已改成消息单元指令不直接读第 2、3 页 uniform（只在槽数大于 64 时起作用），没上机验证。
   - `PANVK_G2_HIER_MASK=172`：`GPU_ACTIVE` b 68.13 / 67.47 / 68.10 / 67.65，h 70.66 / 68.01 / 68.94 / 68.58（每秒占比，受帧率影响：h1 是 25.85 fps、b1 25.06 fps；按每帧 h1 与 b 相同），tiler 迭代器也没有改善。
   - `PAN_G2_CBUF_ADDR=1`：68.29 / 68.43 / 69.05 / 67.87，发射数也不变（4083 对 4068 M/s），带这种寻址的顶点 shader 在标题场景里很少执行。LOR 每三角形 45.94 / 46.07 对 46.17 / 45.95。
   - 回归 h + c 36/0；同日原厂 65.45%。三个开关都保持默认。
61. **tiler 一侧还看得到的差别**：两边几乎全部图元都走 DVS（`PRIM_VISIBLE_DVS` 1.12 M/s 对 1.37 M/s）。`PRIMASSY_POS_SHADER_WAIT`（图元装配等位置 shader）每秒 26 M 周期对 21.4 M，也就是我们的位置 shader 更慢。另外三个大顶点 shader（`45182217`、`8b9fe75f`、`59bee4f3`）的 UBO 读在逐顶点的二分查找循环里（翻译层模拟全局内存查地址表，36 个循环）；`59bee4f3` 里有 4 个相邻的 32 位 `load_ssbo` 没合并，因为开了 robustness2 时我们不向量化 SSBO。
62. **GPU 满载时差距是 1.24 倍**（chain237，`sgtotk/c237`，exp184 默认对原厂，GPU 锁 238.74 MHz、DDR 2750，每个驱动先预热，四轮窗口内 `skipped` 全是 0）：
   - fps：我们 17.09 / 16.34 / 16.69 / 17.05（平均 16.79），原厂 20.60 / 21.06 / 20.99 / 20.41（20.77），**1.237 倍**。412.8 MHz 下两边都是约 25.6 fps，看不出这个差距。
   - 每帧（`analysis/perframe.py`）：`GPU_ACTIVE` 1021 万对 867 万周期（1.18 倍）；`EXEC_CORE_ACTIVE` 1.21 倍；发射 1.40 倍；`EXEC_INSTR_CVT` 2859 万对 1321 万（2.17 倍，多出的约占发射差距的三分之一）；`ATTR_ISSUE` 3.1 倍；`LS_MEM_READ_SHORT` 2.0 倍；`EXEC_STARVE_ICACHE` 1.45 倍。迭代器：片元 617 万对 553 万，tiler 171 万对 120 万，compute 102 万对 128 万。`CSHWIF0/1/2_WAIT_BLOCKED` 259 / 121 / 175 万对 35 / 9 / 59 万。三角形、外部读写两边相同。
   - 帧时间拆开：我们 59.6 ms = GPU 忙 42.8 + 空闲 16.8；原厂 48.1 = 36.3 + 11.8。412.8 MHz 时空闲是 12.7 对 13.5 ms，降频后我们的空闲变长、原厂的变短。游戏日志里每 2 秒等 GPU 的时间 370–404 ms 对 350–365 ms。怀疑驱动的在途上限（`PANVK_KBASE_INFLIGHT_FRAMES=1`）在 GPU 慢时把 CPU 挡在提交里，见 chain239。
   - 加权静态统计（`analysis/unitsrc.py`，prof178 片元）：CVT 单元占指令 34%，其中 `MOV` 10.9%、`MOV_IMM` 3.2%、`BRANCH` / `JUMP` 5%、`FMIN` / `FMAX` 4.2%。最热的片元 shader `705ed879`（采样 17%，全屏贴图拷贝）执行 7 条，其中 3 条 `MOV`：两条把预载的 r0 / r1 拷到 r28 / r29 给 `ATEST`，一条给 `BLEND` 装 alpha 常数。
   - 以后编译器开关在 238.74 MHz 下测（chain238）。
63. **GPU 满载时编译器开关有效，四项改为默认**（chain238，`sgtotk/c238`，exp184，238.74 MHz，四组轮换，窗口内 `skipped` 全 0）：
   - s = `tex.size.fau=3` + `empty.if=1` + `isel=131327`，k = s + `preload.direct=1`（`FUSE_CSEL` 本来就默认开）。带 k 回归 36/0。
   - fps：b 16.75 / 16.76 / 16.77 / 17.10（16.85），s 17.30 / 16.84 / 17.52 / 17.55（17.30，+2.7%），k 17.37 / 17.94 / 17.21 / 17.46（17.50，+3.9%），8 对全部是 s、k 快。
   - 每帧：`GPU_ACTIVE` b 1022 万、s 1005 万（−1.6%）、k 1002 万（−1.9%）；发射 1.608 亿 → 1.523 亿 → 1.457 亿（−9.4%）；CVT 2856 万 → 2564 万 → 2228 万（−22%）。k 的 `LS_MEM_WRITE_FULL` +16%（60 万 → 70 万），溢出多了。
   - exp185（`1c73efc`）把这四项改为默认：`PAN_G2_TEX_SIZE_FAU=3`、`PAN_G2_EMPTY_IF=1`、`PAN_G2_ISEL=131327`、`PAN_G2_PRELOAD_DIRECT=1`。确认见 chain240。
   - 主机回放（TOTK 片元 155 个，shaderdb 统计）：`PRELOAD_DIRECT` 单独看总指令 58083 → 59007，几乎全部来自 `fs-82`（4837 → 5984，溢出 1057 → 1640）；去掉它是 −0.4%，CVT 26862 → 26122。原因是片元 shader 全程让出 r1（混合 shader 从 r1 读 sample ID），`BLEND` 的颜色要放到 r8–r11（有时多两条 `MOV`）。`fs-82` 这样的大 shader 在标题场景里没有采样（prof178 里 30 KB 以上的二进制采样都在 0.07% 以下）。
   - 注意：`work/ophist.py` 会把 IR 后面打印的反汇编也算进去，静态计数用 `BIFROST_MESA_DEBUG=shaderdb` 的统计行。
64. **在途上限不是 GPU 满载时空闲变长的原因**（chain239，`sgtotk/c239`，exp184，238.74 MHz）：fps b 16.85 / 17.30 / 17.17，`inflight.frames=2` 16.85 / 17.36 / 16.60，`=4` 16.95 / 16.88 / 17.52，都在波动内。下一个怀疑是 CPU 调频（调频器 `xres`）：GPU 慢时我们的游戏线程等得更多，CPU 可能降频，录制变慢；chain240 每秒记录三个 CPU 簇的频率，和原厂对比。
65. **exp185 确认**（chain240，`sgtotk/c240`，238.74 MHz，每次换驱动先预热，窗口内 `skipped` 全 0）：
   - 回归（默认值）36/0，dmesg 0。
   - TOTK fps：exp184 16.79 / 17.40 / 16.88 / 17.20（17.07），exp185 17.69 / 17.71 / 18.04 / 17.63（17.77，**+4.1%**），原厂 20.77 / 20.73 / 20.49（20.66）。差距 1.21 → **1.16 倍**。
   - 每帧（exp185 对原厂）：`GPU_ACTIVE` 996 万对 875 万（1.14 倍）；片元迭代器 598 万对 562 万（+6%）；tiler 迭代器 172 万对 121 万，compute 103 万对 129 万，两项合计 275 万对 249 万（+10%；单看 tiler 的 +42% 是 §58 说过的归因差别，本节提交说明里的“tiler 多 42%”按此更正）；发射 1.452 亿对 1.156 亿；CVT 2219 万对 1326 万；FMA 2946 万对 2729 万；`ATTR_ISSUE` 263 万对 100 万；`LS_MEM_WRITE_FULL` 70 万对 22 万（溢出）；`CSHWIF0/1/2_WAIT_BLOCKED` 仍是原厂的 7 / 13 / 3 倍。
   - CPU 频率（每秒采样，窗口内平均）：大核簇（policy8）三边都是 1.22–1.27 GHz；中核簇我们 1.43–1.73 GHz（平均约 1.57），原厂 1.74–1.75 GHz；小核差不多。原厂帧率高、CPU 更忙也会让调频更高，因果分不开。
   - LOR（`LOR_DDR=1`）两版都是 60 fps，画面正常；TOTK 标题画面正常。
66. **`KBITS=3` + ISEL 231935 不改默认**（chain241，`sgtotk/c241`，exp185，238.74 MHz，b / c / d 各四轮轮换；回归带 d 36/0，dmesg 0，已还原）：
   - fps：b（默认）17.08 / 18.06 / 17.34 / 16.94（17.36），c（`kbits=3` + `isel=231935`）17.57 / 17.63 / 17.93 / 17.63（17.69），d（c + `cbuf.addr=1`）17.89 / 17.50 / 18.35 / 17.07（17.70）。b 的波动比差值大。
   - 每帧：`GPU_ACTIVE` b 平均 997 万、c 992 万（−0.5%），发射 −1.1%，CVT −3%。**`LS_MEM_WRITE_FULL` 70 万 → 134 万**，而离线回放里 c 的溢出总数是变少的。原因没查：离线总数不按热度加权，离线 combo 里有一个片元 shader 多了 3 个溢出，一个热 shader 就能翻过来；游戏里的编译（带 UBO / BDA 提升）也可能和回放语料不同。以后的离线 sweep 要按 FS_PROFILE 样本加权。
   - 收益在噪声里，还多了一倍溢出写，三个开关都保持默认关。
67. **屏障加宽不是 VT 等待的来源**（chain242，`sgtotk/c242`，exp185，238.74 MHz，b / n 各四轮）：n = `bda.widen.never=1`（只测量，不加宽）。
   - fps：b 17.55 / 17.63 / 17.86 / 17.43（17.62），n 17.41 / 17.50 / 18.22 / 17.58（17.68）。
   - 每帧计数两边一样：`CSHWIF0_WAIT_BLOCKED` b 234–262 万、n 243–267 万；`GPU_ACTIVE`、各迭代器、`MCU_ACTIVE`、`LSU_ACTIVE` 都在同一范围。
   - `CSHWIF0` 每帧约 240 万周期的等待另有来源，没查清。HWIF 编号和子队列的对应没有证据（2.47 的表里同一驱动换配置后阻塞的编号会变），这里不写成 VT。
   - 没有阳性对照：所有计数完全不变也正是开关没生效时的样子。chain243 加一轮 `diagnostics=1` + `widen.never=1` 看 `bufwstat`。
68. **差距的拆分**（chain240，n1–n4 平均对 v1 / v2 平均，每帧，共约 121 万周期）：片元迭代器 +36 万；tiler 加 compute +26 万；迭代器重叠少 +32 万（三个迭代器之和减 `GPU_ITER_ACTIVE`：我们 62 万，原厂 94 万）；没有迭代器在跑的时间 +27 万。
   - 前两项是 shader 工作量。编译器这条线的弹性已经很低：chain238 发射 −9% 换 `GPU_ACTIVE` −2%，chain241 −1.1% 换 −0.5%。按 2.59 的单价，发射量完全追平原厂也只值约 60 万。
   - 后两项约 59 万是队列串行化和命令流开销。原厂多用一路 HWIF（`CSHWIF3_ENABLED` 每帧 700 万，我们 0）。
   - CPU 调频不是独立的杠杆：三个簇的频率两边在波动内，GPU 利用率 74% 对 75.6%，空闲时间跟着 GPU 时间等比例变。片元线程数已持平（`FRAG_SHADER_THREADS` 1.01 倍），HSR / prepass 不再看。
   - 同时排除：TOTK 片元 shader 只用 32 位浮点（语料 157 个 NIR 的 `bit_sizes_float` 全是 0x20，没有 f16 换算），原厂多出的 `EXEC_INSTR_NARROW`（每帧 240 万对 16 万）不是游戏走了不同的 fp16 路径。**更正**：SPIR-V 里有 `RelaxedPrecision`（如 `35e1a81a` 有 548 处），原厂按 16 位编；对应开关 `PAN_G2_MEDIUMP`（exp186，默认关），上机结果待 chain245。
69. **队列串行化的上限：约 +19%**（chain243，238.74 MHz，DDR 2750，exp185）。p = `debug.mesa.panvk.g2.barrier.skip.pairs=130`（只为测量：去掉 VT←FRAG 和 COMPUTE←FRAG 的屏障等待，不安全）。
   - fps：b 17.35 / 17.77 / 16.98（平均 17.37）；p 20.72 / 20.90 / 20.63（平均 20.75，+19.5%，与 chain240 原厂 20.66 相当）。l = `lazy.waits=1` 反而更慢：14.72 / 16.14 / 15.73，且 `GPU_ACTIVE MHz` 只有 158–178，GPU 有空闲，不用。
   - 每帧：`GPU_ACTIVE` b 9.99–10.13M，p 8.54–8.72M（原厂 8.74M）。三个迭代器之和减 `GPU_ITER_ACTIVE` 的重叠 b 0.62M，p 2.2M；没有迭代器的时间 b 1.88M，p 1.55M。p 的片元迭代器不变（5.88–6.03M），tiler 和 compute 迭代器因重叠拉长。
   - **`CSHWIFn_WAIT_BLOCKED` 不是串行化指标**：p 的 CSHWIF0 反而升到 2.89–3.13M。§67 用它判断"加宽不是 VT 等待的来源"的推理作废，结论本身另由 gn 的正对照支持：`widen=3887/0`、`3999/0`（g 为 `4466/848`），widen.never 生效，fps 与计数器仍不变。
   - p 的截图正常。regress、dmesg 0，库和属性已还原。
   - 系统调频器下（GPU、DDR 不锁）：exp185 23.73 / 23.20，原厂 23.49 / 22.72。**验收数字已持平**（23.47 对 23.11）；锁 238.74 MHz 下仍是 1.16 倍，即同样帧率我们要更高的频率。
   - l 轮的 `gpu_mhz` 是 254 / 254 / 288：`pinfreq.sh` 每 5 秒重设，系统中间会把频率抬上去。已改为每秒重设（`168b723`）。l 在更高频率下仍更慢，结论不变；但这只说明 `LAZY_WAITS` 这个开关本身更慢：它会关掉默认的 `QUIET_SKIP` 和 `OWED_COMPUTE` 判断（chain244 的 gl 轮 `x01` 从 1296 升到 3566 每秒），合法版本要建在默认的 `g2_quiet_defer` 路径上。
70. **chain244**（exp185，238.74 MHz，DDR 2750）。
   - `PANVK_G2_HOST_BY_STAGE=1`：负载下 `vulkan_unatt` 模式 0–8 各 0/4 失败，regress 36/0，dmesg 0。fps b 17.74 / 18.35 / 17.20 / 17.28 / 17.04 / 17.51（平均 17.52），h 17.82 / 17.41 / 17.43 / 17.55（17.55）；每帧 `CACHE_FLUSH_CYCLES` b 236–239k，h 237–243k。**没效果**，关掉这条线：多出的刷新周期不是 HOST 位造成的。
   - 拆分 §69 的上限：q = `skip.pairs=2`（只去 VT←FRAG）19.95 / 19.40，c = `skip.pairs=128`（只去 COMPUTE←FRAG）20.17 / 19.84。每帧 `GPU_ACTIVE` b 9.89–9.93M，q 9.02–9.13M（−8.5%），c 8.93–9.03M（−9.4%），两个都去（p）8.6M（−14%）。两条等待各占一半，部分叠加。指令数和光栅化 quad 数在 2% 内，工作量相同。
   - 默认配置的 recstat（gd，每秒，约 18 fps）：`x01`（屏障要 VT 等 FRAG）1296 / 1155，`x02` 705 / 644，VT 延后后实际发出的等待 1881 / 1694，draw 路径提前发出 `vtdraw` tex 59 / vs 286 / fs 64，合计约 410，只占 VT 发出等待的约四分之一；其余在哪里发出要靠 exp187 的 `vtf=` 计数。
   - TOTK 的 247 个 shader（顶点 107、片元 123、计算 17）都不用 `PhysicalStorageBuffer`，内存访问全走描述符。17 个计算 shader 都是 3 个 SSBO 加若干 UBO，不写图像，一部分采样纹理。
   - 下一步：chain246 测 `PANVK_G2_VT_SPLIT=1`（exp187）：render pass 开始时 VT 同时延后了等 COMPUTE 和等 FRAG，原来两者一起发出；位 0 只发等 COMPUTE 的，等 FRAG 的照 draw 规则继续延后。
71. **chain246：`PANVK_G2_VT_SPLIT=1` 没收益**（exp187，238.74 MHz）。负载下 `vulkan_unatt` 0–8 各 0/4，regress 36/0，dmesg 0。fps b 17.78 / 18.14 / 17.48 / 17.89（17.82），s 17.78 / 17.90 / 18.35 / 17.44（17.87）；每帧 `GPU_ACTIVE` b 9.92–9.99M，s 9.96–10.10M。默认关，不再追。
   - 延后的 VT←FRAG 等待在哪里发出（recstat `vtf=`，每秒，约 18 fps）：默认 signal 242、render pass 开始 381、draw 393、命令缓冲结束 253；开 split 后开始处 0，draw 599（`vtdraw` vs 277 → 380，fs 61 → 161），signal 435。只是往后挪了几步，pass 里第一个带缺页记录原子写的顶点 shader 或片元存储写之后照样要等。
   - TOTK 两 pass 之间的屏障（c219 的 8952 个 pass）：66% 只有片元屏障（`10000>780`，VT 本来不等），25% 是全屏障没有 dispatch，9% 是"全屏障、dispatch、全屏障"。后一种是 FRAG → COMPUTE → VT 的依赖链，dispatch 很可能读上一 pass 的输出；§70 里 q、c 各自都能拿到一半收益与此一致。
   - 结论：合法地去掉这些等待需要按地址范围跟踪资源（TOTK 的 shader 不用 BDA，理论上可行），工作量大、收益上限约 +19% 且原厂本身没有这样做（它的迭代器重叠 0.94M，p 是 2.2M）。暂不做。
72. **`PAN_G2_MEDIUMP=1` 在 exp186 上编译崩溃**（chain245）：TOTK 和 fsrun 都 0 帧，regress 36/0（回归 shader 没有 `RelaxedPrecision`），dmesg 0。fsrun 报 `Invalid v15 encoding stage=4 word=009cd80030010004: FRCP.f16 r4.h11` 后段错误。
   - 原因：Arm 的 v9–v14 编码里 FRCP/FRSQ/FPCLASS.f16 的源只有第 28 位 lane，第 29 位保留；Mesa 按 2 位 swizzle 打包，恒等 swizzle（h01=2）和 h11 都设第 29 位，v15 转换器因此找不到匹配的旧编码。`9f448b8` 只保留第 0 位（就是第 0 分量取的半字）。
   - 主机检查：`replay_nir` 加 `MALI_G2_REPLAY_MEDIUMP=1`，把所有 32 位浮点 ALU 改成 16 位。TOTK 157 个 NIR 全部编过，没有编码错误；fs-85（热点 `7d5010c1`）425 → 384 条指令，FMA 303 → 257，溢出 3:5 → 0:0。实际只有带 `RelaxedPrecision` 的结果走 16 位：TOTK 里是片元模块 `35e1a81a`（548 处）、`c4c0d3cf`（9）、`dee0a3e8`（5）和计算模块 `d217b2ca`（3）。
   - 下一步：chain247 用 exp188 重测（先确认三个片元模块能编过，再测 fsrun 和 238.74 MHz 游戏轮；`EXEC_INSTR_NARROW` 是正对照，应从每帧 0.16M 往原厂的 2.4M 走）。
73. **chain247：`PAN_G2_MEDIUMP=1` 能用，收益很小；默认改 1（只对片元）**（exp188，238.74 MHz，DDR 2750）。regress 36/0，dmesg 0，b1 / m1 截图都正常。
   - fsrun `35e1a81a`（979.2 MHz，1920×1120）：输出哈希 m0、m1 相同；9 遍每帧 2.58 / 2.67 → 2.37 / 2.34 ms（约 −10%），1 遍 0.45–0.54 → 0.32–0.33 ms。`c4c0d3cf`（颜色输出太多）和 `dee0a3e8`（set 1 资源，段错误）不开 MEDIUMP 时 fsrun 也跑不了，由游戏轮覆盖。
   - 游戏：fps b 17.55 / 17.92 / 17.81 / 17.42（17.68），m 17.53 / 17.42 / 17.74 / 17.62（17.58）。每帧 `EXEC_INSTR_NARROW` 0.17 → 2.8M（原厂 2.4M，正对照生效）；发射槽 146.3 → 144.8M（−1%），`ITER_FRAG_ACTIVE` 6.04 → 5.96M（−1%），`GPU_ACTIVE` 10.02 → 9.97M（−0.5%，m4 比所有 b 都高，在波动边上）。
   - 默认改 1 的理由：和原厂对 `RelaxedPrecision` 的处理一致，计数器方向一致，画面无变化；LOR 的 shader 没有这个修饰，不受影响。关掉：`debug.mesa.pan.g2.mediump=0`。
   - 同频对原厂（c240 v1/v2 对 c246 b1/b2，每帧）：`GPU_ACTIVE` 8.73 对 9.93M，`ITER_FRAG` 5.60 对 5.97，`ITER_TILER` 1.20 对 1.71，`ITER_COMP` 1.28 对 1.03；发射槽 115 对 145M，CVT 13.2 对 22.2M，FMA 27.2 对 29.5M；`ATTR_ISSUE` 1.0 对 2.6M，`LS_MEM_READ_FULL` 60 对 413k，`LS_MEM_READ_SHORT` 1.57 对 2.63M。
   - 下一步：chain248 在 238.74 MHz 关掉缩短代码的编译器默认项（`FOLD_FRAG_W`、`LUT3`、`TEX_SIZE_FAU`、`EMPTY_IF`、`GCM_VN`、`ISEL` 位 17），量 GPU 受限时每个发射槽值多少时间。之前"发射少了、时间不变"的结论都是在 412.8 MHz（GPU 只忙 65–69%）下得到的。
74. **GPU 满载时编译器方向重新有价值**（chain248，`sgtotk/c248`，exp188，238.74 MHz）。o = 关掉缩短代码的编译器默认项（`fold.frag.w=0`、`lut3=0`、`tex.size.fau=0`、`empty.if=0`、`gcm.vn=0`、`isel=255`）。
   - fps：b 17.87 / 17.08 / 17.78 / 17.93，o 16.45 / 16.06 / 16.52 / 16.67（约 −7%）。dmesg 0，已还原。
   - 每帧：发射槽 +20.6M（+14%）对应 `GPU_ACTIVE` +0.54M（+5.4%）、`ITER_FRAG_ACTIVE` +7.7%，即**每 1M 发射槽约 0.026M GPU 周期**。我们比原厂多约 30M 发射槽（145 对 115M），约合 0.8M，占 `GPU_ACTIVE` 差距 1.2M 的大头。§68 里"编译器弹性很低"是在 412.8 MHz（GPU 只忙 65–69%）或小改动上得到的，GPU 受限时不成立。
75. **chain249：`KBITS=3`、`ISEL=262143` 都不改默认**（`sgtotk/c249`，exp189 = MEDIUMP 默认 1，238.74 MHz）。回归带 k + i 36/0，dmesg 0，已还原。
   - fps：b 18.04 / 17.72 / 18.24，k（`kbits=3`）17.93 / 17.94 / 18.13，i（`isel=262143`）17.32 / 17.77 / 18.24。每帧 `GPU_ACTIVE` b 10.16 / 9.99 / 9.78，k 9.98 / 9.96 / 9.95，i 9.90 / 9.88 / 9.90；发射槽 b 约 145.6M，k 不变（标题场景不执行），i −1.2%，`LS_MEM_WRITE_FULL` i +6%。收益在波动内。
   - exp189 的 `LS_MEM_WRITE_FULL` 每帧 686k → 316k（MEDIUMP 去掉了 `35e1a81a` 的溢出），原厂 218k。
76. **v15 的单条 `FLOG.f32` / `FEXPF.f32`**（`653a5af`，`PAN_G2_ISEL` 位 19，默认关）：原厂的 pow 是 `FLOG`、`FMUL`、`FEXPF` 三条；我们 log2 用 5 条、exp2 用 3 条。两条在 v15 的 SFU 表指令组里（opcode2 16、17），布局与 `FRCP.f32` 相同，按 `FRCP.f32` 打包后改 opcode2。
   - 主机：TOTK 157 个 NIR 回放 0 失败，静态 64525 → 62930（−2.5%）。
   - 上机数值（`fixtures/fsrun_logexp.frag`，64×32 RGBA32F，`fsrun_logexp.py` 按 float ULP 比对，含 0、负数、±200、inf）：两边 0 个坏像素；最大误差 log2 0.7 → 1.4 ulp，exp2 2.9 → 2.9，pow 6.5 → 9.3。底数是 2。
   - 238.74 MHz 游戏轮见 chain250。
   - 同时试过（没提交）：LCRA 先放向量再放标量（想让喂给 `TEX` 等的 `MOV` 变成自拷贝）。语料总量 −0.3%，热 shader 有升有降（fs-109 +5、fs-5 −55），按热度加权约 +0.1%，还有两个大 shader 从 0 溢出变成 10:238。放弃。
77. **`FSQRT.f32` 和 chain250 中止**（2026-12-14）。
   - `385e19a`：位 19 也把 rcp(rsq(x)) 编成 `FSQRT.f32`（opcode2 7）。主机回放 fs-109 384 → 371（含 FLOG / FEXPF），fs-5 804 → 800，编码通过。`fsrun_logexp` 改为输入在 float 里精确、四路（log2、exp2、pow、sqrt）分别按 ULP 比对。**还没上机**：exp190 不含这一步。
   - chain250（exp190，`isel=655615`）跑完回归 36/0 和两轮预热（w0 18.05 fps，wf 17.59 fps，`skipped` 0）后按用户要求停止，没有对比轮。还原已核对：库、属性、频率、dmesg 0。
   - 下一步：带 FSQRT 出新包，先 `fsrun_logexp` 验数值，再重跑 chain250。
78. **位 19 上机验证并改为默认**（2026-12-15，exp191，chain251，`sgtotk/c251`）。
   - 数值（`device/logexp.sh`）：开位 19 时 `fsrun_logexp` 的输出和原厂驱动逐字节相同（log2 1.8、exp2 0.6、pow 5.4、sqrt 0.6 ulp，0 坏像素）；默认路径 sqrt 1.4 ulp。注意取二进制结果要用 `adb exec-out`：`adb shell cat` 会把 `\n` 改成 `\r\n`，第一次看起来三份结果全错。
   - 238.74 MHz、DDR 2750，回归 36/0，10 轮 `skipped` 全 0，dmesg 0。fps：b 17.88 / 17.42 / 16.86 / 17.55（17.43），f 18.30 / 17.85 / 17.05 / 17.55（17.69，+1.5%）。
   - 每帧（4 轮平均）：`GPU_ACTIVE` 998 万 → 990 万（−0.8%），发射 1.448 亿 → 1.422 亿（−1.8%），SFU 203 万 → 189 万（−7%），CVT 2247 万 → 2208 万。各轮之间约 ±2%，单看 `GPU_ACTIVE` 不显著；SFU 每对都降，发射 4 对里 3 对降（b4 / f4 持平），静态指令 −2.5%，数值又和原厂一致，所以改为默认：`PAN_G2_ISEL` 131327 → **655615**（exp192）。
   - 本轮几次 `gpu_mhz` 报 254–288：开头一段时间频率还没锁住，属轮间噪声的一部分。
79. **chain252：当前驱动的片元热度、`PAN_G2_UNROLL=1` 在 238.74 MHz 下重测**（exp192，`sgtotk/c252`、`sgtotk/prof192`）。
   - 热度（系统调频一轮，22.50 fps，267 个二进制）：`movsrc.py` 里开头搬预载寄存器的 `MOV` 1.22% → 0.17%（`PRELOAD_DIRECT`），给 `BLEND` 凑寄存器的 1.41% → 0.73%；剩下最多的是写常数的 `MOV_IMM` 4.05% 和给 `TEX_SINGLE` 凑坐标的 `MOV` 2.54%。最热的 `239dfd50`（19%，全屏拷贝）只执行 5 条。`unitsrc.py` 里的 `?` 18.6% 几乎全是二进制末尾补齐的零字，不执行，只是让静态加权的分母偏大。
   - `bef3661f`（6%，即 prof178 的 `3a73c962`，SMAA 边缘搜索）：展开后的循环每个提前退出的出口写一条 `MOV_IMM`（当时的循环次数），再连过最多 8 条无条件 `BRANCH` 才到汇合点。
   - A/B（回归带 u 36/0，10 轮 `skipped` 全 0，dmesg 0）：每帧 `GPU_ACTIVE` b 995 / 992 / 1023 / 999 万，u 976 / 995 / 998 / 978 万（平均 −1.5%，4 对里 3 对降）；发射 1.443 亿 → 1.415 亿（−2.0%，4 对都降），CVT 4 对都降。fps b 17.86、u 17.53，但单轮 fps 噪声大：每 2 秒的 fps 在 13–22 之间跳（标题动画），`gpu_mhz` 报 238–271（见下条）。按每帧计数器的判据 u 更好，用 chain253 复测确认。
   - 锁频漏：`gpu_mhz` 是采样窗口里每 2 秒读一次 `cur_freq` 的平均，报 254–288 说明有采样点不在 238.74 MHz。`totkab2.sh` 的 `pinfreq.sh` 从 115 s 改成 140 s 后预热轮仍报 254，所以不是窗口尾部解锁，而是系统约每 30 s 把上限改回、下一秒才被重新锁住的短暂升频。计数器（第 62–95 s）同样受影响，但只占很少的时间。
   - 每帧 `LS_MEM_WRITE_FULL` 约 219k，已和原厂（218k）持平。
   - 离线另看了几项：`PAN_G2_ISEL` 位 12+13（分支前的等待）在 TOTK 语料上只少 16 条指令、670 个 `NOP` 里少 23 个，`ATEST` 前的 `NOP.wait0126` 没动，不做。`VAR_TEX`（读插值和取样合成一条）：原厂代码段（`sgfs*/run-*`，56 个 `BLEND`）里只出现 2 次，不做。**`TEX_DUAL`**：同一段原厂代码有 16 条 `TEX_DUAL` 对 26 条 `TEX_SINGLE`，我们一条没有。Mesa 的 NIR 合并（`pan_nir_lower_tex.c` 的 `va_try_lower_tex_dual_impl`，生成 `nir_texop_dual_pan`）只给 Rust 后端（`PAN_USE_KRAID`）用，C 后端没有 `TEX_DUAL` 操作码（`valhall.c.py` 里列为 TODO）。TOTK 语料（post-lower NIR，同块、同操作、同坐标、同 flags）675 次取样里 65 对可合并，`fs-5`（即 `bef3661f`）5 对、`fs-35` 6 对、`fs-111`–`118` 各 3 对。
80. **chain253：`PAN_G2_UNROLL=1` 复测（exp192，238.74 MHz，锁频 140 s，`sgtotk/c253`）**。回归带 u 36/0，10 轮 dmesg 0。
   - fps b 17.17 / 17.12 / 17.98 / 17.72（17.50），u 17.44 / 17.38 / 17.64 / 17.14（17.40）。每帧 `GPU_ACTIVE` b 1004 / 997 / 972 / 974 万（987 万），u 1000 / 1000 / 987 / 976 万（991 万）。
   - 每帧 `FRAG_QUADS_RAST` 在各轮之间差到 3.5%（2132 万–2208 万），发射跟着它走。按每个 quad 算的发射：b 6.553 / 6.538 / 6.503 / 6.509（6.526），u 6.547 / 6.490 / 6.506 / 6.544（6.522），两组没有差别。chain252 里 u 发射低 2% 是场景差异：同样按 quad 算就看不出来。
   - 结论：`PAN_G2_UNROLL` 保持 0。以后比较发射、指令数这类量，先除以 `FRAG_QUADS_RAST`。
81. **`TEX_DUAL`（`PAN_G2_ISEL` 位 20，exp193，默认关）**。
   - 编码来自上游 Kraid（`kraid/nir.rs`、`isa-v15.xml`）：第一个纹理的写掩码任意；第二个纹理只能写前 N 个分量，紧跟在第一个纹理结果之后的下一个整寄存器；`sr_write_count` 是两者寄存器数之和，第二个掩码由它推出。64 位源放两个 narrow 句柄，坐标、LOD 模式、`skip` 共用。v14 编码里 `TEX_DUAL` 是 0x12F（`TEX_SINGLE` 0x128），位 47 是第二个纹理的宽度，生成的 v15 转换器已经支持。
   - 实现：`pan_nir_g2_fuse_tex_dual`（`pan_nir_lower_tex.c`）在 `bifrost_compile_shader_nir` 里 GCM 之后、常量标量化之前运行，所以 `replay_nir` 也能测。它在已 lower 的 NIR 上找同块、同操作、同 `backend_flags`、同坐标、narrow 字为 0 的两次取样；常量层号走 narrow 字的数组纹理不合并（narrow 字为 0 也可能是层 0）。bi 里仍是 `TEX_SINGLE`，多一个 `tex_dual_comps`，寄存器数和打包按它算。8 个寄存器的结果超过 `SPLIT`、`STORE`、`LOAD` 的 4 个寄存器上限，所以 `bi_emit_split_i32` 放宽到 8，spill 的存按 4 个寄存器一段，取按每个源单独取，spill 对齐 5–7 个寄存器的取整到 8。
   - 回放（TOTK 语料 155 个片元 + 2 个顶点）：默认 ISEL 下二进制和 HEAD 逐字节相同；开位 20 全部通过，指令 62780 → 62725。`fs-35` 273 → 254，`fs-113` 476 → 491、`fs-63` 1000 → 1014（8 寄存器结果让 spill 变多）。语料里同坐标取样对 151 个，109 个同块可合，41 个跨块。
   - 上机数值检查（`device/txdual.sh`）：`fsrun_tx_dual`（全读、部分读、`textureLod 0`、bias）和 `fsrun_tx_dual2`（8 分量全读、16 位、cube、shadow），开位 20 后输出与默认逐字节相同；纹理指令 6 → 3、8 → 4，总指令 39 → 32、80 → 70（坐标的搬运也少了）。
   - TOTK A/B（chain254，exp193，238.74 MHz，d = `PAN_G2_ISEL=1704191`，`sgtotk/c254`）：带 d 的回归 36/36，10 轮 `skipped` 全 0，dmesg 0，标题画面正常。按每个 quad 算：发射 −0.55%，CVT −1.7%（4 对都降），纹理消息 flit 约 −3%，但 `GPU_ACTIVE` −0.03%、`FRAG_ACTIVE` −0.3%，GPU 时间没变。fps b 17.99 / 18.01 / 17.85 / 17.53（17.85），d 17.29 / 17.26 / 17.95 / 17.30（17.45）；每帧 GPU 时间相同而 d 每秒忙得少，像是噪声，但也不是收益。
   - 结论：位 20 保持默认关。TOTK 标题画面不受纹理发射限制，省下的发射换不成 GPU 时间。
82. **VT←FRAG 等待在 draw 处的首要原因（“顶点 shader 有全局写”）是什么写**（离线，`sgtotk/spv`）。
   - TOTK 的 107 个顶点 shader 里有 22 个带 `OpAtomicIAdd`，全部写 set 0 binding 22；片元 shader 123 个里有 12 个带原子写，其中 8 个写 binding 22，4 个写 binding 21。
   - 这是转译器的故障记录：对计数器原子加 1，返回值小于 64 时再写一条记录（`0-0ce1977f` 第 775 行起）。顶点和片元 shader 原子写的是同一个计数器，应用的屏障要求片元的写先于顶点的写完成，返回的序号因此可观察。
   - 结论：draw 处这条等待（§71 每秒约 280–380 次）驱动不能合法去掉；它依赖的是计数器和记录的内容，按地址范围跟踪也去不掉。剩下的 begin / signal / end 处的等待见 §71。这条线（VT←FRAG，上限 −8.5% `GPU_ACTIVE`）就此关闭。
83. **COMPUTE←FRAG 那一半同样去不掉**（离线，`sgtotk/spv` 的 17 个计算 shader）。
   - 每个计算 shader 都绑定三个 SSBO：binding 17（只读）、21、22。binding 22 是 §82 的故障记录计数器，17 个里有 11 个对它原子写；`d217b2ca` 对 binding 21 原子写。没有一个写图像，所以输出只能写进 binding 21。从 4 个片元 shader 对 binding 21 原子写、顶点 shader 把它标成只读来看，binding 21 是转译器模拟的整块客户机内存。
   - 17 个里有 9 个采样纹理，这些纹理可能就是上一个 pass 的渲染目标。
   - 计算和片元 shader 经过同一个大 SSBO 和故障记录计数器互相依赖，地址在 shader 里算出，录制时按地址范围也分不开。COMPUTE←FRAG 的等待（§70 上限 −9.4%）驱动同样不能合法去掉。
   - 队列串行化这条线（§69 的 +19% 上限）整体关闭：两半的等待都是 TOTK 的资源用法要求的。
84. **更正 §82–83：只有静态证据，不能据此关闭队列串行化这条线。**
   - §82 / §83 统计的是 shader 里有没有原子写（顶点 107 个里 22 个、片元 123 个里 12 个、计算 17 个里 12 个）。只有被等待的片元工作里真的跑过碰全局内存的片元 shader，才存在冲突；其余大多数片元 shader 不碰 SSBO。
   - draw 处的判断只看 `vs->info.writes_global`，没有看等待的片元工作做过什么；§83 也没查计算 shader 的 `OpStore` 写哪个 binding，“输出只能写进 binding 21”和“模拟客户机内存”是推测，而且只看了每个 shader 的第一个 `OpAtomic`。
   - 合法收紧需要处理 WAR：片元 shader 通过 UBO / texel buffer 读过的内存，顶点或计算 shader 随后写，这要按地址比较，不能只看 SSBO。在写这部分之前先测运行时比例。
   - exp194 加诊断计数（只在 `diagnostics=1` 时计数，默认路径不变）：`waitwhy` 行的 `vsw` 把“顶点 shader 写内存”触发的等待按“顶点 shader 也读纹理 / 等待的片元工作写过内存 / 只读过全局内存 / 没碰全局内存”分开；`csf` 对遇到延后 COMPUTE←FRAG 等待的 dispatch 做同样的拆分（再按计算 shader 写不写内存分开）；`draw_fsglobal` 是片元 shader 碰全局内存的 draw 数。shader 是否碰全局内存在后端编译前按 NIR 的 `global` / `ssbo` 访问判断（`pan_shader_info.uses_global`，放在原来的填充字节里，结构体大小不变）。测量见 chain255。
85. **片元阶段不是差距所在；延后等待的运行时拆分**（chain255，exp194，`sgtotk/c255`；chain256，exp195，诊断轮存为 `c255/gd2-diag.txt`；238.74 MHz、DDR 2750，回归 36/0，dmesg 0，库已还原）。
   - 同日 TOTK fps：exp194 17.30 / 17.38 / 17.89（17.52），原厂 20.58 / 20.15（20.37），1.16 倍。
   - 每帧（b1–b3 对 v1 / v2）：`GPU_ACTIVE` 9.82M 对 8.90M（+10%）；`FRAG_ACTIVE` 67.1M 对 65.8M（+2%）；片元迭代器 5.84M 对 5.65M（+3.5%）；tiler 迭代器 1.70M 对 1.21M，compute 迭代器 1.02M 对 1.29M。发射 141.7M 对 116.9M（+21%），CVT 22.0M 对 13.5M，FMA 28.8M 对 27.6M，`ATTR_ISSUE` 2.61M 对 1.03M，`EXEC_STARVE_ICACHE` 8.0M 对 5.7M。`LS_MEM_WRITE_FULL` 已持平（218k 对 222k）。片元线程数相同；原厂的光栅化 quad 多 15%（prepass 再光栅化一遍），所以按 quad 归一化会误导，这里按帧比。
   - 结论：多出的约 20% 发射几乎没有变成片元时间，片元阶段只差 2%。差距在片元以外（tiler 迭代器、各队列之间的串行），编译器这条线对 `GPU_ACTIVE` 的余地很小。
   - `waitwhy`（chain256，每秒，三段平均）：draw 处因顶点 shader 写内存而发出的 VT←FRAG 等待约 278，其中被等的片元工作写过内存 19、只读过全局内存 112、没碰全局内存 143；顶点 shader 同时读纹理的 0。遇到延后 COMPUTE←FRAG 等待的 dispatch 约 291，其中计算 shader 采样纹理 157、片元写过内存 115、只读过全局内存 11、都没有 7（计算 shader 都写内存）。片元 shader 碰全局内存的 draw 每秒约 800。exp194 的 chain255 诊断轮没有这一行（trace 文件只放行固定前缀的统计行），exp195 改成以 `recstat waitwhy` 开头。
   - 可收紧的部分：VT 侧约一半（143 / 278）的 draw 处等待，被等的片元工作只经 UBO / 纹理读内存。去掉它们要先确认顶点 shader 写的缓冲没有被这些片元 shader 当 UBO / texel buffer 读（WAR），也就是按地址比较；而且 draw 处只占 VT←FRAG 发出点的约三分之一（其余在 render pass 开始 390、signal 248、命令缓冲结束 250），§71 的 split 实验说明等待会挪到后面的发出点。计算侧 94% 是采样纹理或片元写过内存，前者要知道采样的图像是不是被等 pass 的附件。
   - LOR（`LOR_DDR=1`，exp194）：59.99 / 59.98 fps，封顶，画面正常。
86. **只丢“干净”的等待也值约 5%，各占全部的四到五成**（chain257，exp196，`sgtotk/c257`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 测量用开关 `PANVK_G2_SKIP_NOGLOBAL`（不安全，默认 0）：位 0 在屏障处丢掉 VT←FRAG，条件是上次延后这条等待以来录的片元 shader 都没碰全局内存；位 1 对 COMPUTE←FRAG 同理。不检查顶点 shader 读纹理、计算 shader 采样附件、片元 UBO 读与后面写之间的 WAR，所以只用来估值。
   - 每帧 `GPU_ACTIVE`：b（默认）9.93 / 9.94 / 9.91 / 10.00M（平均 9.94）；n（位 0）9.42 / 9.54（9.48，**−4.7%**）；c（位 1）9.31 / 9.57（9.44，**−5.1%**）；q（`skip.pairs=2`，全部 VT←FRAG）8.77（−11.8%）；k（`skip.pairs=128`，全部 COMPUTE←FRAG）8.93（−10.2%）。发射和光栅化 quad 在 2% 内，工作量相同。
   - fps：b 17.88 / 17.81 / 17.15 / 17.13（17.49），n 18.66 / 18.65，c 18.87 / 18.22，q 19.90，k 19.80。n1、c1 截图正常。
   - 诊断轮（`waitwhy`，每秒）：`csf` 里计算 shader 采样纹理的约 156 次中，被等片元工作没碰全局内存的（`csf_tex_clean`）约 60 次；计算侧干净的合计约 67 / 291。
   - 结论：两半里“被等片元工作没碰全局内存”的子集各值约 5%，合起来可能接近原厂差距的一半。合法版本还要处理：顶点 shader 读纹理（可能是附件，draw 处已有规则）、计算 shader 采样的图像是不是被等 pass 的附件、片元 UBO / texel buffer 读与顶点 / 计算写内存之间的 WAR（TOTK 的三个 UBO 都带 storage 用途，`g2_ubo_storage_seen` 恒为 1，要逐个 buffer 比地址），以及命令缓冲结束、signal 处的等待。
87. **合法形状（照常延后、在发出点取消）只值约 2%，不做**（chain258，exp197，`sgtotk/c258`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 测量用开关 `PANVK_G2_SKIP_CLEAN_SITES`（不安全，默认 0）：等待照常延后，到掩码里的发出点（位 = `enum panvk_g2_lazy_site`，计算侧 +8）时，若此前录的片元 shader 都没碰全局内存，就取消这条等待（保留延后的缓存刷新）；draw 处顶点 shader 读纹理或条件渲染时不取消。这是合法版本唯一可能的形状：屏障处还不知道后面的消费者是谁。
   - 每帧 `GPU_ACTIVE`（b 四轮 9.77 / 9.85 / 9.97 / 9.84M，平均 9.86）；括号里是除以发射槽后的变化（各轮发射差到 2.7%）：s1（draw + 计算 builder，520）9.76（−1.0%）；s2（+ render pass 开始，524）9.68（−2.2%）；s3（+ signal，781）9.62（−2.2%）；s4（所有发出点含命令缓冲结束，4893）9.77（−2.6%）；x1（`skip.noglobal=3`，两半都在屏障处丢）9.41（−4.0%）。fps：b 17.63 / 17.16 / 17.60 / 17.59，s1 18.18，s2 17.95，s3 18.16，s4 18.04，x1 17.78。每种设置只跑一轮，单轮噪声约 1%。
   - 诊断轮（s4）：每秒取消 VT←FRAG 约 550 次、COMPUTE←FRAG 约 100 次。
   - 结论：延后后再取消只拿到屏障处丢弃的一半左右（约 2–2.5%）。原因之一是到发出点时累积的片元工作更多，“没碰全局内存”更少成立。合法版本还不能在命令缓冲结束和 signal 处取消，还要加地址 / 图像检查，预计只剩 1–2%，复杂度和风险都不划算，暂不做。两个测量开关保留，默认 0。
88. **UBO 推送在 GPU 满载时值约 6%；命令流 LSU 多出的部分全来自它；剩下的 `ATTR_ISSUE` 是下一个目标**（chain259，exp192，`sgtotk/c259`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 同日对原厂（§85 / c255），前端块里我们多的是 `LSU_ACTIVE`（命令流读写）每帧 750k 对 400k、`CACHE_FLUSH_CYCLES` 238k 对 145k，`CSHWIFn_WAIT_BLOCKED` 不是串行化指标（§69）。
   - 每帧：b（默认 `PAN_G2_UBO_PUSH=7`）`GPU_ACTIVE` 9.72 / 9.81 / 10.13M（9.89），u0 / z1（`=0`）10.48 / 10.48（**+6.0%**），u1 / v1（`=1`，只做片元）10.09 / 10.38（10.23，+3.4%）。`LSU_ACTIVE` b 740–775k，`=0` 379–385k（原厂 400k），`=1` 507–510k。`ATTR_ISSUE` b 2.59–2.71M，`=0` 11.8M，`=1` 4.6–4.9M，原厂 1.0M。fps：b 17.17 / 17.45 / 17.70，`=0` 15.94 / 16.20，`=1` 16.95 / 16.23。
   - 结论：命令流多出的 LSU 时间就是每个 draw 拷贝提升字，换来的 shader 侧节省更大，默认值 7 保持。位 1 / 2（顶点、写内存的 shader）在 412.8 MHz 时看不出（§10），GPU 满载时约值 3%。从 `=1` 到 `=7`，`ATTR_ISSUE` 每少 1M，`GPU_ACTIVE` 约少 0.16M；剩下比原厂多的约 1.6M `ATTR_ISSUE` 按这个比例约值 0.25M（约 2.5%）。
89. **锁频下 GPU 空闲多出的部分不是驱动的 CPU 开销**（chain260 / 261，exp192 / exp198 对原厂，`sgtotk/c260`、`c261`，238.74 MHz、DDR 2750，观察轮，不设开关；dmesg 0，库已还原）。
   - 按时钟算，每帧 GPU 空闲（时钟 / fps − `GPU_ACTIVE`）我们约 3.8M 周期、原厂约 2.8M（c255），和 `GPU_ACTIVE` 的差距（约 0.9M）一样大。
   - chain260 的 ftrace（`mali_gpu_active_cycle_counter`、mali kcpu fence、游戏线程调度，每轮 4 s）：GPU 空闲时间几乎全落在游戏录制线程 `Thread-9` 运行的时候（我们 19.2 / 17.7 ms/帧，原厂 13.4 / 16.5）。schedstat（28 s）：`Thread-9` 每帧 CPU 我们 43.6 / 47.1 ms，原厂 37.5 / 39.0。我们每秒建 206–220 个 kcpu fence（每次带 signal 的提交都建 sync file），原厂 23–34 个。
   - chain261 的调用链 profile（`Thread-9`，cpu-clock 4000 Hz，10 s）：两边线程 CPU 每秒都是 0.708 s（忙约 71%），按库分：游戏 `libmain` 0.415 对 0.383 s/s，libc（几乎全是 memmove）0.198 对 0.230，驱动（`libvulkan_panfrost.so` 对 `libGLES_mali.so`）0.067 对 0.066，内核 0.020 对 0.020。`libmain` 里一半以上是一个三方合并循环（新数据和旧快照逐 8 字节比较，不同的写进目标，`+1e0c64`–`+1e0c84`）。按帧算，这个循环除一条指令外各 PC 的时间两边相等，memmove 也相等（10.45 对 10.47 ms/帧），多出的约 5.2 ms/帧几乎全在循环头 `+1e0c64`（10.25 对 5.01 ms/帧）。（§90：这一条的“读停顿”解释不成立，见下。）
   - 结论（§90 修正）：`Thread-9` 每帧多出的 CPU 时间不是“帧长了摊得多”，原因见 §90。驱动 API 本身在这个线程上的 CPU 和原厂相当（每帧 3.7 对 3.2 ms）。每次提交都建 sync file 的开销包含在这 3.7 ms 里，没有单独的收益。
90. **`Thread-9` 每帧多出的时间不是内存属性、不是系统帧调度，驱动在这个线程上每帧多执行约 8M 条指令**（chain262–268，exp198 / 199 对原厂，`sgtotk/c262`–`c268`，238.74 MHz、DDR 2750，观察轮；dmesg 0，库已还原）。
   - 内存类型（chain262，exp199 诊断行 `recstat memalloc / memmap / memsync`）：TOTK 只映射一块 128 MB 的 `HOST_CACHED` 内存（我们的类型 2），每帧 invalidate 约 1.4 MB；`HOST_COHERENT` 类型只做小块映射和 flush。
   - 合并循环读哪里（chain263，simpleperf 用户寄存器 + `/proc/<pid>/maps`）：两边 `x27`（新数据）都落在 `/dev/mali0` 的缓存映射里（我们 128 MB 一块，原厂 128 MB 和 256 MB 两块），`x19` 在堆上，`x28` 是匿名的 guest 内存。3 s 里采到的段的分布两边相近，最长约 1.4 MB。
   - `tools/vulkan_readback`（GPU 写后 CPU 比较读）：128 MB 时两个驱动的缓存类型都是约 8 GB/s，非缓存类型约 1 GB/s，没有差别；GPU 节点 `system-coherency = 0x1f`（没有 IO 一致性）。
   - PMU（chain264，`Thread-9` 5 s）：每帧周期 61.9 / 58.8M 对 59.6 / 57.6M，访存停顿 27.0 / 28.4M 对 30.9 / 28.5M，末级缓存读缺失 125k / 127k 对 120k / 113k，都没有比原厂多。有效频率我们 1.60 / 1.53 GHz、原厂 1.79 / 1.70 GHz；chain266 的 p2 是 1.80 GHz，但 fps 仍是 17.37 对 21.45，所以频率是 governor 跟着负载走的结果，不是原因。chain265 把中核簇锁在 1804.8 MHz 后 TOTK 掉到 7 fps，这种锁法会改变调度，作废。
   - 系统帧调度（chain266）：两个驱动下 L3 都停在 417.8 MHz（`powersave`），`user_freq` 都是 0，SchedGenius 都没接管，所以锁频比较里的差距和它无关。exp200 的 `PANVK_KBASE_FRAME_FENCE_DONE`（默认 0）留给不锁频时再测。
   - 按指令采样（chain268，每 200000 条一个样本，5 s）：每帧指令我们 29.4M、原厂 22.1M。`libmain` 12.6 对 13.0M（其中合并循环 7.4 对 7.6M），libc 5.9 对 6.5M，驱动 10.0M 对 1.9M（同一脚本按样本叶子帧统计；`report --sort dso` 给原厂驱动 18.43%，口径不同，不用）。多出的指令全在驱动的命令录制里，分散在 `cs_load_to`、`prepare_push_uniforms`、`panvk_cmd_draw`、`cmd_emit_dcd`、`cs_wait_slots`、`cs_reserve_instrs`、`emit_barrier_csf`、`pan_emit_fb_desc_v15` 等（各占线程指令的 1–2%）。按时间算驱动每帧只多约 0.5 ms（c261：3.7 对 3.2 ms）。
   - 结论：合并循环圈数相同，内存属性和缓存缺失相同，系统调度两边都没接管，CPU 频率是结果。`Thread-9` 每帧忙的时间我们约 40–43 ms、原厂约 33–34 ms，这个差距还没有完全解释；驱动的命令录制指令数约是原厂的 5 倍，但按时间只多约 0.5 ms，减它收益有限。c266 的 p2 在 1.80 GHz 下每帧约 77M 周期（c264 为 59–62M），多出的周期既不是指令也不是访存停顿（指令 2.53G、停顿 1.99G，都比 p1 少），像是按时间消耗的；两边 `Thread-9` 忙占比在同一链里总是相等（c260 0.79 / 0.80 对 0.78 / 0.79，c261 0.708 对 0.707，c264 0.68 对 0.69 / 0.71）。
91. **`Thread-9` 每帧的运行时间跟着帧长走，CPU 这条线关掉；只去掉 VT←FRAG 等待就接近原厂帧率**（chain269，exp198，`sgtotk/c269`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - q = `PANVK_G2_BARRIER_SKIP_PAIRS=2`（只去 VT←FRAG，不安全，只测量），只改 GPU 侧。`Thread-9` 用 `simpleperf stat` 5 s。

     | 轮 | fps | 每帧 `GPU_ACTIVE` | `Thread-9` 忙占比 | 每帧运行 | 有效频率 | 每帧周期 |
     | --- | --- | --- | --- | --- | --- | --- |
     | b1 | 17.88 | 9.96M | 69.4% | 38.8 ms | 1.58 GHz | 61.2M |
     | q1 | 20.48 | 8.94M | 71.3% | 34.8 ms | 1.76 GHz | 61.4M |
     | b2 | 16.87 | 10.39M | 70.6% | 41.8 ms | 1.51 GHz | 63.2M |
     | q2 | 19.44 | 9.02M | 69.8% | 35.9 ms | 1.72 GHz | 61.6M |

   - 结论：每帧周期不变，忙占比钉在约 70%，CPU 频率由 governor 跟负载定，所以 `Thread-9` 每帧的运行时间是帧长的结果（§89、§90 里“我们每帧忙 40–43 ms、原厂 33–34 ms”同理）。驱动在这个线程上多的约 8M 条指令只值约 0.5 ms。差距回到 GPU 侧：只去 VT←FRAG 等待，`GPU_ACTIVE` −10% / −13%，fps +15%（平均 19.96），接近原厂（同条件 20.6–21.6），和 §70 / §86 的 q 是同一结果。
   - 度量：`Thread-9` 忙占比钉在约 0.7，帧长约等于它每帧不在 CPU 上的时间 ÷ 0.3。这段时间 b 为 17.1 / 17.5 ms，q 为 14.0 / 15.5 ms，原厂（c264）14.7 / 13.6 ms；整个差距是每帧约 3 ms，放大约 3 倍。之后的 A/B 都报这个数。
92. **`PANVK_KBASE_WAIT_POLL=1` 在锁频下也没有作用**（chain270，exp198，`sgtotk/c270`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 起因：chain260 的 trace 里，`Thread-9` 每帧约 4.4 次 ≥1 ms 的睡眠，平均约 3.5 ms（原厂约 4.1 次、3.2 ms）；睡眠里最后一次 mali fence 触发到它被调度回来，中位约 0.3 ms，p90 约 4 ms。
   - 结果（每帧不在 CPU 上的时间按 `simpleperf stat` 的运行时间算）：w（`WAIT_POLL=1`）fps 18.01 / 18.51 / 17.77，16.2 / 18.2 / 17.4 ms；b（默认）18.04 / 17.74，17.8 / 15.9 ms。两组没有差别，和 2.63 §6 的结论一致：fence 转发延迟不是差距所在。

93. **原厂的 VT 队列同样在每个屏障处等片元队列，不延后；差距是我们 VT 这一段更长，不是多了这条等待**（chain271，原厂 TOTK，vsnapdrv 第 70 s 快照，`tools/work/vsnap271/seq-*.txt`；dmesg 0）。
   - 快照里 24 个 0x11000 的命令环，4 个在用：VT（`5ff7bcd000`，`RUN_IDVS2` / `FINISH_TILING`）、片元（`5ff7bb9000`）、两个计算环（`5ff7bef000`、`5ff7ba5000`，后者也跑少量 `RUN_FRAGMENT2`）。按 INC / DEC 配对，共享记分板项是“一对队列一项”：片元→VT #8、片元→计算 #6 / #3，计算→VT #4 / #9，计算→片元 #12 / #2，计算之间 #5 / #7，VT→片元是 tiling 用的 #1。所有 INC 都是 `defer_immediate`、掩码 `0xfffc`（等本队列全部迭代器槽），和我们 `g2_sbw_give` 的形状一样。
   - VT 环每个 pass：`(DEC #4 #8 #9)×k → INC #0/#1 → FLUSH → RUN_COMPUTE → RUN_IDVS2… → FINISH_TILING → INC #0/#1`。窗口内 104 个 tiling pass、45 处等待、取走 #8 共 81 个（k = 1–5，连续几个屏障就连取几个）。片元环每个 pass 结束后要么 `+6 +8 +3`（向三个队列各发一个，连续屏障时重复），要么 `-12 -2`（等两个计算队列）。也就是说原厂在屏障处立即发等待，每个 ALL→ALL 屏障 VT 都等片元，没有延后、也没有按资源取消。
   - VT 环上每个 pass 前的 `RUN_COMPUTE` 紧跟 `HEAP_OPERATION.vt_start`，只有 1×1×1 个工作组，是每 pass 的小辅助作业，不是把顶点工作挪到计算。
   - 结论：VT←FRAG 串行化两边都有。§86 / §91 里只去这条等待能追上原厂，是因为去掉后我们较长的 VT 段被片元时间盖住了；原厂的 VT 段本来就短（§85：tiler 迭代器每帧 1.70M 对 1.21M，`ATTR_ISSUE` 2.61M 对 1.03M）。在 VT←FRAG 等待上找合法的取消形状（§87）没有原厂先例，这条线关闭；下一步查 VT 段（顶点 shader、IDVS、tiler）为什么长。
94. **更正 §93：命令环只能说明“原厂也串行 VT←FRAG、频率和我们相当”，不能说明差距在 VT 段更长。**
   - 命令环分不出等待是在屏障处发出的还是延后到 pass 开始才发的，§93 的“立即、不延后”去掉。INC 的掩码也不都是 `0xfffc`：`5ff7ba5000` 有 182 个掩码为 `#1` 的 INC（`#1, #9` 和 `#1, #7` 各 91）。VT 环的解码超时（rc 124，没有环尾标记），序列在前 24 KB 后就没有新的同步 / 运行指令，统计只来自这一段。
   - 频率对比：c255 诊断轮每秒 3176 个 pass、VT←FRAG 发出 1269 次，即每 pass 0.40 次；原厂 VT 环每个 tiling pass 0.43 处等待（45 / 104）。同一量级，原厂并没有少等。
   - “VT 段更长”不成立：§85 里 tiler 迭代器 +0.49M、compute 迭代器 −0.27M，三个迭代器之和只多 0.41M；`GPU_ACTIVE` 减三个迭代器之和，我们 1.26M、原厂 0.75M，多出 0.51M。迭代器并发时 `GPU_ACTIVE` 是并集，这个残差大说明我们各队列重叠得少（或者迭代器以外的活跃时间多），而不是哪一段工作本身长。
   - 下一步：用 u_trace（`MESA_GPU_TRACES=print_csv`）拿我们每个 pass 在 VT / 片元 / 计算子队列上的 GPU 时间戳，直接看重叠和空档。exp201 在 render / barrier 结束事件里带上子队列号（render 的 flags 第 28–29 位，barrier 的 `sync_wait` 第 4–5 位），默认路径不变。
95. **u_trace 时间线：去掉 VT←FRAG 后，命令缓冲在 GPU 上的时间少 12–19%，少的是 VT pass 中途等片元、片元又等这个 pass 的 tiling；计算 dispatch 和其他队列完全不重叠**（chain273，exp202，`sgtotk/c273/*-iv.txt`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 工具：exp201 在 render / barrier 结束事件里带子队列号；exp202 让 kbase 提交路径也处理 u_trace（chain272 用 exp201 拿到的是空文件：kbase 路径从不 flush）。可重复提交的命令缓冲用克隆流拷出时间戳，克隆流在每个子队列等本命令缓冲的时间戳写完，所以开追踪后每个命令缓冲结尾多一次排空，fps 约低 14%（w0 不追踪 19.00；t1 16.40、t2 16.01；q1 19.25）。只比较同样开追踪的轮。render 区间 = 该子队列命令流走到 pass 开始 → 本 pass 工作全部完成；片元的区间包含等 tiling 的时间。每轮取第 70–80 s 的 10 s。
   - 每帧（ms，开追踪的帧长 t1 61.0、t2 62.5、q1 52.0）：

     | 轮 | 命令缓冲在 GPU 上（并集） | render / dispatch 并集 | 命令缓冲内空闲 | 命令缓冲外空闲 | VT render 区间和 | 片元区间里等本 pass tiling | 计算 dispatch | 计算 barrier |
     | --- | --- | --- | --- | --- | --- | --- | --- | --- |
     | t1 | 36.51 | 33.54 | 2.97 | 24.46 | 22.37 | （配对不可靠） | 4.34 | 21.13 |
     | t2 | 33.83 | 31.06 | 2.77 | 28.63 | 20.78 | 20.48 | 3.97 | 19.74 |
     | q1 | 29.58 | 27.22 | 2.36 | 22.36 | 11.47 | 5.92 | 4.29 | 18.31 |

   - 命令缓冲里 GPU 几乎一直有活（空闲 2.4–3 ms / 帧，多半落在 barrier / 缓存刷新里）；大块空闲在命令缓冲之外（每帧约 1.5–1.8 段 ≥1 ms），即 GPU 没有已提交的工作，和 §89 的“空闲落在 `Thread-9` 录制时”一致。
   - VT 每个 pass 的时长中位数两边都是约 24 µs，p90 从 241 µs 降到 121 µs：差在少数 pass 中途等片元（draw 处的延后等待在 pass 开始之后才发）。片元又等这个 pass 的 tiling，两个队列一来一回。
   - 计算 dispatch 和 VT、片元的重叠都是 0；计算子队列在 barrier 里等的时间每帧 18–21 ms。
   - 下一步：弄清原厂同样每屏障都让 VT 等片元（§93、§94）却没有这段损失的原因——等待放在 pass 之前还是 pass 中间、令牌对应的是哪个片元 pass。
96. **更正 §95，并按三角形把默认、去 VT←FRAG、原厂放在一起比：去掉这条等待就到原厂的 `GPU_ACTIVE`；默认和原厂的差约一半是工作量、约四成是重叠**（离线，c257、c269、c255、c273 的计数器，`tools/analysis/busy.py`；原厂 VT 环 `tools/work/vsnap271/seq-5ff7bcd000.txt`）。
   - §95 的绝对数被追踪放大：每百万三角形 `GPU_ACTIVE`（占时钟的百分比 ÷ 三角形 M/s，同一场景下和每帧成正比）开追踪的 t1 / t2 为 13.04 / 12.98，不追踪的 w0 为 12.06（+8%），`MCU_ACTIVE` 26% 对 17.6%。去 VT←FRAG 的效果开追踪是 −11%（q1 11.61），不追踪是 −7.4%（下表）。所以 §95 标题的“12–19%”是追踪下的数。
   - “命令缓冲外的时间就是 GPU 空闲”不成立：t1 的 `GPU_ACTIVE` 约占帧长的 75%（约 45.6 ms / 帧），比命令缓冲区间的并集（36.5 ms）多；克隆流和固件的时间都在命令缓冲区间之外。“命令缓冲里 GPU 几乎一直有活”也不成立，render 区间包含等待。§95 里可靠的只有：去掉 VT←FRAG 后 VT render 区间之和从 20.8–22.4 降到 11.5 ms / 帧，p90 从 241 µs 降到 121 µs；t1 的配对错位一格，不用它的配对数。
   - 每百万三角形（不追踪；b = c257 b1–b4，q = c257 q1、c269 q1 / q2，原厂 = c255 v1 / v2）：

     | | b | q | 原厂 |
     | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 11.8 | 10.95 | 10.8 |
     | `GPU_ITER_ACTIVE`（三个迭代器的并集） | 9.62 | 8.9 | 8.75 |
     | 三个迭代器之和 | 10.4 | 11.0 | 9.9 |
     | 重叠（之和 − 并集） | 0.75 | 2.08 | 1.15 |
     | 迭代器以外（`GPU_ACTIVE` − 并集） | 2.2 | 2.0 | 2.05 |

     迭代器分项（b 对原厂）：片元 7.09 对 6.82，tiler 2.08 对 1.47，compute 1.24 对 1.57。
   - 结论：q 到了原厂的水平，所以“原厂同样等却不亏”这个问题成立。b 比原厂多约 1.0：约 0.5 是迭代器工作多（tiler +0.6 最多），约 0.4 是重叠少，约 0.15 在迭代器以外。q 的迭代器之和反而比 b 多 0.6（重叠时各自变慢），靠重叠补回来。
   - 原厂 VT 环的等待位置：95 个 tiling pass 里，`DEC #8` 有 78 个在两个 pass 之间（上一个 `FINISH_TILING` 之后、下一个 `RUN_IDVS2` 之前），3 个在 pass 中间。我们 draw 处的延后等待（每秒约 390 次，§85）发在 pass 中间，但我们的 render 区间从 `begin_render` 算起，而 BEGIN 处的等待在它之前，所以 u_trace 分不出“pass 中途等”和“开头就等”，要看我们自己的命令环。
97. **离线复核外部建议的几条代码问题，exp203 加四个开关并修 `PANVK_G2_BARRIER_SKIP_PAIRS`，还没上平板测**（离线；代码、原厂环 `tools/work/vsnap271/ring-bcd-head.txt`、c273 的 u_trace 区间文件）。
   - **`BARRIER_SKIP_PAIRS` 的排空检查漏了 IRD 延后的信号，§96 的 q 不是只去 VT←FRAG。** IRD 位 4 放宽时把片元队列的迭代器等待挪进 `g2_signal_defer_sb[frag]`、清掉 `wait_sb_mask`；跳过逻辑最后一轮（“还有人等的子队列必须先排空”）只看 `wait_sb_mask`，于是这类屏障里所有等片元队列的边都被删掉。`SP=2` 本应只去 VT←FRAG，实际也去掉了这些屏障里的 COMPUTE←FRAG。exp203 改成两个掩码一起看。这个开关默认 0，只影响测量轮。§70、§86、§91、§95、§96 里 VT←FRAG 和 COMPUTE←FRAG 的份额要用 exp203 重测（chain274 的 `SP=2 / 128 / 130`）。
   - **`RUN_IDVS2.stage`**：原厂 VT 环里 `RUN_IDVS2` 第 6 字节都是 `02`（Vertex），我们一直是 0（Internal）。原厂计算队列的 `RUN_COMPUTE` 也是 0，所以只差 IDVS。新开关 `PANVK_G2_IDVS_STAGE`（默认 0）写进 `cs_builder_conf`，`cs_run_idvs2` 用它。效果未知：可能只是计数器归类，也可能影响调度，tiler 迭代器（§96 多 0.6 / 百万三角形）是要看的指标。原厂 `flags_override` 是 0x30208 / 0x70208（draw mode、index type、深度剔除、Secondary Shader），只是覆盖图元标志，没动。
   - **命令缓冲结束的缓存 clean**：t2（开追踪）10 s 里每帧约 19.5 个命令缓冲；每个子队列约一半的命令缓冲没有任何 render / dispatch / meta，`finish_cs` 照样做一次 L2+LSC clean。这次 clean 的区间平均 16–19 µs，占所有缓存刷新区间的约 29%（每帧 0.97 / 3.3 ms，开追踪）。按这个比例折到不开追踪的 `CACHE_FLUSH_CYCLES`（每帧约 238k），这次 clean 约 70k 周期 / 帧，不到 `GPU_ACTIVE` 的 1%；原厂是 145k，它大约能补上计数器差距的大部分，但对帧时间作用很小，看 `f` 轮要看每帧 `CACHE_FLUSH_CYCLES`，不能只看 fps。kbase 每次提交在三个子队列末尾都做 L2/LSC clean+invalidate 之后才 signal，命令池内存只在这之后才回收，所以 kbase 上这次 clean 是重复的。新开关 `PANVK_G2_FINISH_NOFLUSH=1` 在 kbase 上跳过它（panthor 不变），保留 `cs_wait_slots` 和错误码读取。   - **静默判断 `pos0=1`**：c219 的诊断里 10398 条 `quietmiss`，`pos0=1` 的分两类：4260 条（41%）是命令缓冲开头、三个队列都还没录任何东西时的第一个屏障（`pos=1 d=0`）。这时队列可能还在跑上一个命令缓冲的工作，Vulkan 屏障要等它；2840 条是上次记录后队列录了新工作、没有 signal 过，本来就不静默。两类都不是误判，不改。
   - **计算 shader 的 UBO 推送**：§96 按三角形算计算迭代器我们 1.24、原厂 1.57，但这不能说明计算不慢：原厂 VT 环每个 tiling pass 有一个 `RUN_COMPUTE` 辅助任务算在计算迭代器里，重叠多时各迭代器也会变慢（§96）。收益没量出来，先放着。
   - **共享 scoreboard 令牌上限**：c219 `sbwstat` 每秒 160–500 次 `cap`。到上限时 `g2_sbw_give` 让等待方把这个 entry 里的令牌全部取走，等于等到源队列最新的点；等待处（`g2_sbw_wait`）也是一次取完，可能多等比需要更新的点。原厂环里同一 entry 在不等任何东西的情况下连发 INC 最多 74 次（计算环 #2）、39 次（VT 环 #1），说明它不在生产方限数。新开关 `PANVK_G2_SBW_PARTIAL`：位 0 用一个 16 项队列记每个令牌的点，只取到需要的那个，到上限时只取最老的；位 1 另外把同一 entry 在本命令缓冲里所有令牌的 defer slot 并到新令牌上，保证 INC 按顺序落地。位 0 依赖延后的 INC 按录制顺序执行，这一点没有文档证实；一次取完不依赖顺序（全部 DEC 完就等于全部 INC 都落地了），所以位 0 单开并不和默认等价，位 1 才补上顺序。
   - **提升到 FAU 的 UBO 字逐 draw 重拷**：`prepare_push_uniforms` 只要 shader 有提升的字，每个 draw 都重新分配 push uniform 块，并在 VT 队列上用命令流 load / store 再拷一遍。新开关 `PANVK_G2_PROMO_REUSE=1`：push uniform 不脏、shader 相同、每段提升字的源地址和字数都相同、中间没录过任何依赖（屏障、事件等待、执行二级命令缓冲都会让计数器加一）时，沿用上一个 draw 的块。GPU 写 UBO 内存后要让后面的 draw 看见，Vulkan 要求中间有依赖，所以计数器没变就说明源数据没变。片元 shader 有 pilot 或贴图尺寸字时不沿用。命中率不知道，`sbwstat` 末尾加了 `promo_copy` / `promo_reuse` 每秒次数。
   - **ADPF（不锁频路线）**：`PANVK_G2_ADPF` / `ADPF_THREADS` 早就有，LOR 不锁频 19.7 → 36.5 fps（2.20），但 TOTK 上测过没用（chain146，2.52–2.68 第 9 条：会话建成了，fps 没变；TOTK 自己有 hint 会话）。外部建议的“按 CPU / GPU 分开上报（`reportActualWorkDuration2`）”没试过，要不锁频在平板上测，这次没做。
   - exp203 已编译（`tools/work/builds/exp203/`）；chain274（`tools/device/chains/chain274.sh`）先在 8 进程负载下跑 `vulkan_unatt` 和 regress（`IDVS_STAGE=2`、`FINISH_NOFLUSH=1`、`SBW_PARTIAL=1`、`PROMO_REUSE=1` 一起开），再在 238.74 MHz 下跑 TOTK：w0 b1 s1 f1 t1 r1 pv pc pa b2 s2 f2 t2 r2 qv qc qa（`SP` 三种各两轮，因为要分的份额只有几个百分点，和 b 轮之间的波动同量级），最后一轮开诊断数 `PROMO_REUSE` 的命中率。
98. **chain274（exp203，238.74 MHz，DDR 2750）：同时去掉 VT←FRAG 和 COMPUTE←FRAG 每三角形 `GPU_ACTIVE` −10%，低于原厂；只去其中一个各约 −1–2%。新的四个开关都没有可测的 `GPU_ACTIVE` 收益**（`tools/device/chains/chain274.sh`，`sgtotk/c274/*-cnt*.json`）。
   - 第一次启动时平板的通知栏盖在游戏上（截图是锁屏通知界面），w0 / b1 只有 4.5 fps，作废。chain274 改成每轮前唤醒、收起通知栏，60 s 时记前台窗口，不是游戏就停；`skip1` 参数跳过已经过了的第 1 段。重跑的 17 轮前台都是游戏。
   - 第 1 段（四个开关一起开）：负载下 `vulkan_unatt` 模式 0–8 各 0/4 失败，regress 36/0，dmesg 0。
   - 每帧 pass 数各轮都是 324–328，所以每帧工作量不变；但计数器窗口和日志 fps 窗口对不齐（三角形 / 帧从 357k 漂到 343k），下面用同一窗口的“每百万三角形 `GPU_ACTIVE`”（占时钟 % ÷ 三角形 M/s）。

     | 轮 | fps | `GPU_ACTIVE` / 百万三角形 |
     | --- | --- | --- |
     | b1 / b2 | 17.73 / 17.51 | 11.85 / 11.84 |
     | s（`IDVS_STAGE=2`） | 17.67 / 17.36 | 11.83 / 11.97 |
     | f（`FINISH_NOFLUSH=1`） | 18.18 / 18.00 | 11.92 / 11.81 |
     | t（`SBW_PARTIAL=1`） | 18.02 / 17.36 | 11.87 / 11.88 |
     | r（`PROMO_REUSE=1`） | 18.27 / 17.91 | 11.83 / 11.76 |
     | pv / qv（`SKIP_PAIRS=2`，只去 VT←FRAG） | 18.10 / 18.80 | 11.72 / 11.62 |
     | pc / qc（`=128`，只去 COMPUTE←FRAG） | 18.25 / 18.03 | 11.76 / 11.78 |
     | pa / qa（`=130`，两个都去） | 21.20 / 21.34 | 10.59 / 10.65 |

   - **两条等待要一起去才有用**，合起来 −10%，到了原厂（10.8）以下；单去一条只有 −1–2%。猜测是传递等待：只去 VT←FRAG 时 VT 还等计算队列，计算队列等片元队列；只去 COMPUTE←FRAG 时 VT 仍直接等片元。还没验证（要看单去一条时剩下的等待发在哪、有多少按需令牌）。§96 的 q 轮（修复前的 `SP=2`）实际去掉了一部分 COMPUTE←FRAG，所以接近了原厂。`SKIP_NOGLOBAL` 走同一个排空检查，§86 的 −4.7% / −5.1% 同样被污染，要用 exp203 重测。“把 draw 处等待挪到 pass 开头”只针对 VT←FRAG，单独只值 −1.5%，优先级降低。
   - `IDVS_STAGE=2`：tiler 迭代器每三角形 2.07 对 2.06，没作用，关掉这条线。
   - `FINISH_NOFLUSH=1`：每帧 `CACHE_FLUSH_CYCLES` 240k → 174–178k，和 §97 的估计一致；`GPU_ACTIVE` 不变。可以做默认的候选，但没有可测收益。
   - `SBW_PARTIAL=1`：没作用，搁置。
   - `PROMO_REUSE=1`：每帧 `LSU_ACTIVE` 764k → 685k（−10%），fps 两轮都高约 2%，但每三角形 `GPU_ACTIVE` 只低 0.4%，在噪声内。诊断轮的 grep 抓错了行（`recstat memsync`），命中率没拿到。改默认前要：拿命中率、确认回归里真的走到沿用路径、再查一遍依赖计数器之外有没有能改提升字来源的路径。
   - 离线补充（c219 的 `events.txt`，TOTK 带诊断的一段）：屏障一共 29105 个，按 stage / access 掩码分：

     | 掩码（src>dst:src>dst） | 个数 | 含义 |
     | --- | --- | --- |
     | `780>780:500>7a0` | 8953 | 附件写 → 片元阶段读写（每个 pass 前一个） |
     | `700>80:500>100000000` | 7257 | 附件写 → 片元 shader 采样（pass 后） |
     | `10000>10000:10000>18000` | 6025（另有 108 个带图像的） | ALL_COMMANDS 写 → ALL_COMMANDS 读写 |
     | `10000>780:10000>18000` | 5882 | ALL_COMMANDS → 片元阶段 |
     | `10000>4000`、`1000>4000` | 880 | 给 host 读 |

     目标阶段只有片元的屏障不会产生 VT←FRAG 或 COMPUTE←FRAG，所以这两条等待全部来自 ALL→ALL 那 6133 个。顺序上几乎每个 pass 是“附件屏障、pass、采样屏障、ALL→ALL”：ALL→ALL 之后到下一个 ALL→ALL 之间，3071 段有 pass，1028 段有 dispatch，2034 段是空的（连着的 ALL→ALL）。也就是游戏每个 pass 后都打一个全量屏障，下一个 pass 的 VT 因此要等上一个 pass 的片元做完，pass 之间没有重叠。
   - 按 Vulkan 的依赖链规则，连续两个 ALL→ALL 屏障是传递的：第二个屏障之后的 VT 本来就要等第一个屏障之前的片元，所以“计算队列先 signal、再结清欠的片元等待”不合法，只去一条等待收益小是规范要求的结果，不是实现缺陷。合法地拿回这 10% 只能靠数据流证明：下一个 pass 的 VT 不读上一个 pass 片元写的东西（VS 不采样图像、片元没有全局写），也不写片元还在读的东西（VS 没有全局写）。剩下的风险是内存别名（同一块内存既是附件又是顶点缓冲），这一点驱动看不到。`SKIP_NOGLOBAL` 只查了片元侧，还缺 VS 侧的图像读取检查。COMPUTE←FRAG 大多真有依赖（后处理 dispatch 读刚渲染的图），只能挪到读图像的 dispatch 前。
   - 收尾：库已还原，属性清空，dmesg 0。GPU 最低频率还原成链开始时读到的 119.37 MHz（第一次启动时读到的是 748.8 MHz，系统自己会改）。
99. **chain275（exp203，238.74 MHz，DDR 2750）：去掉了 drain bug 后，`SKIP_NOGLOBAL=3` 每三角形 `GPU_ACTIVE` −4.2%，`=1`、`=2` 单开各 −0.5% / −1%；两条等待都去（`SKIP_PAIRS=130`）−10.4%。诊断轮的计数和传递等待相符（还没直接检验）。`PROMO_REUSE` 命中约 13%**（`tools/device/chains/chain275.sh`，`sgtotk/c275/`）。
   - 我在用户没回复时自己决定上平板跑：它是已批准的 chain274 的直接后续，同一个驱动；链本身遇到游戏在跑会退出。15 轮的前台检查都没触发，收尾库已还原，属性清空，dmesg 0。
   - 每百万三角形 `GPU_ACTIVE`（两轮）：

     | 轮 | 开关 | fps | `GPU_ACTIVE` / 百万三角形 |
     | --- | --- | --- | --- |
     | b | 默认 | 17.79 / 18.58 | 11.86 / 11.87 |
     | n | `SKIP_NOGLOBAL=1` | 17.36 / 17.40 | 11.73 / 11.88 |
     | m | `=2` | 17.99 / 18.08 | 11.73 / 11.76 |
     | o | `=3` | 18.95 / 19.09 | 11.37 / 11.35 |
     | a | `SKIP_PAIRS=130` | 20.98 / 20.83 | 10.57 / 10.69 |

     §86 的 −4.7% / −5.1% 是 bug 造成的；修好后单开几乎没用，两位一起开才有 −4.2%，约为上限 10.4% 的四成。`=3` 仍然不安全，而且不只缺 VS 侧检查：它在屏障处直接删边，计算队列的 dispatch 路径不会因为 `reads_images` 补发等片元的等待（`panvk_vX_cmd_dispatch.c` 里那段只记统计），读图像的 dispatch（每秒约 150）也丢了等待。所以 −4.2% 只是这类规则的上限的上界，合法版本会更少；单条边的合法变体（`VT_SPLIT=1`，§71；`OWED_COMPUTE`）以前都没收益。
   - 诊断轮（每秒，三个 5 秒窗口的中间一个；下标 0 = VT、1 = FRAG、2 = COMPUTE，`xIJ` 是 I 等 J）：

     | 轮 | `x01` VT←FRAG | `x02` VT←COMPUTE | `x21` COMPUTE←FRAG | VT 发出的等待 |
     | --- | --- | --- | --- | --- |
     | dd 默认 | 1296 | 721 | 1662 | 1899 |
     | dv `SKIP_PAIRS=2` | 0 | 701 | 1619 | 1465 |
     | dc `SKIP_PAIRS=128` | 1295 | 716 | 360 | 1894 |

     只去 VT←FRAG 时，VT←COMPUTE 一条不少（701），而计算队列每次都在等片元，VT 通过计算队列间接等片元，所以收益小；只去 COMPUTE←FRAG 时 VT 还是直接等片元。这和 §98 的依赖链分析相符，但计数相等只说明两者出现在同一批屏障里，不是直接检验；直接检验是 `SKIP_PAIRS=6`（VT 不等 FRAG 也不等 COMPUTE，保留 COMPUTE←FRAG），见 chain276。
   - 默认下 VT 延后的片元等待在哪里发出（dd，每秒）：pass 开始 390、draw 399、命令缓冲结束 261、signal 246。draw 处的原因：VS 有全局写 280、FS 写过存储 62、VS 采样图像 57。VS 采样图像的 draw 很少；但 VS 全局写每秒 280 个 draw，这些等待去不掉。另外每秒约 800 个 draw 的片元 shader 碰全局内存（`draw_fsglobal`），这是 `=1` 单开几乎没效果的原因。
   - `PROMO_REUSE=1`（dr）：每秒 copy 约 8230、reuse 约 1190，命中约 13%，所以 §98 只看到 `LSU_ACTIVE` −10%、`GPU_ACTIVE` 在噪声内。
   - 截图：chain274 / 275 里 `SKIP_PAIRS=130` 各轮的 PNG 明显小（6.3、4.6、6.2、6.8 MB，其他轮 7.5–8.3 MB），画面可能有缺失；链会删掉正常截图，没留下。chain276 改为每轮都保留。
100. **chain276（exp203，238.74 MHz，DDR 2750）：`SKIP_PAIRS=6`（VT 既不等 FRAG 也不等 COMPUTE，COMPUTE←FRAG 保留）每三角形 `GPU_ACTIVE` −10.1%，和 130（−9.9%）一样。收益全部来自 VT 和片元重叠，COMPUTE←FRAG 不用动**（`tools/device/chains/chain276.sh`，`sgtotk/c276/`）。同样是我自己决定跑的。前台检查都没触发，库已还原，属性清空，dmesg 0。

     | 轮 | fps | `GPU_ACTIVE` / 百万三角形 |
     | --- | --- | --- |
     | b（默认） | 17.65 / 17.81 | 11.84 / 11.89 |
     | s（`SKIP_PAIRS=6`） | 21.28 / 21.29 | 10.59 / 10.74 |
     | a（`=130`） | 21.04 / 20.89 | 10.66 / 10.72 |

   - 结合 §99：只去 VT←FRAG（`=2`）−1.5%，因为 VT←COMPUTE（每秒约 700）还在，计算队列又等片元；把 VT 的两条都去掉才有全部收益。这直接检验了 §99 的传递等待。
   - d6（`=6` 加诊断）：`x01`、`x02` 都是 0，COMPUTE←FRAG（`x21`）每秒约 1800，计算队列每秒发出 1190 个等待，tiler 迭代器占时钟 20.5%（b 12.7–13.1%），VT 和片元确实重叠了。
   - 截图：b1 和 s1 都是 TOTK 标题菜单，画面完整，PNG 大小差别来自菜单的发光线条动画，不是缺画面。§99 关于 130 截图偏小的担心可以撤销。
   - 合法版本要解决的是：VT 在 pass 开始处等计算队列（`VT_SPLIT=1` 只留下了这条，§71 无收益），而计算队列的 dispatch 大多真的要等片元（读图像 / 片元写过存储，每秒约 300）。如果 VT 实际不读计算队列写的东西，VT←COMPUTE 就能像 VT←FRAG 一样按 draw 规则延后。先要知道 TOTK 的计算 dispatch 写的是缓冲区还是只写图像：只写图像的话，只有 VS 采样图像的 draw（每秒约 57）需要等。
101. **chain277（exp204，238.74 MHz，默认配置加诊断）：TOTK 每个计算 dispatch 都写缓冲区（`cs_w=buf` 每秒约 940，只写图像和不写的都是 0）。VT 在 pass 开始处等计算队列每秒约 370 次，其中约 170 次在本命令缓冲里自上一次等计算队列以来没有录过 dispatch（含命令缓冲里的第一次，见下）**（`tools/device/chains/chain277.sh`，`sgtotk/c277/dd-diag.txt`）。w0 17.54、dd 18.08 fps，库已还原，dmesg 0。
   - exp204 新加的诊断：`cs_w` 把 dispatch 按写缓冲区（SSBO / 设备地址的 store 或 atomic）/ 只写图像 / 不写分；`vtc` 把 VT 发出的等计算队列的等待按位置（pass 开始 / 其他）和之前有没有写缓冲区的 dispatch 分。

     | `vtc`（每秒） | 之前有写缓冲区的 dispatch | 没有 |
     | --- | --- | --- |
     | pass 开始处 | 197 | 172 |
     | 其他位置 | 85 | 117 |

   - “计算队列只写图像、VT 只在 VS 采样图像时等”这条路走不通：dispatch 全都写缓冲区。
   - 计数有偏差：`cs_wbuf` 是每个命令缓冲的状态，开头总是假，每帧约 19.5 个命令缓冲（每秒约 350），所以“没有”里混着命令缓冲的第一次等待，那些可能在等前一个命令缓冲的 dispatch，不能跳过。exp205 把第一次单独计数，`CmdExecuteCommands` 后也置位。
   - 如果确实没有新 dispatch，那条 VT←COMPUTE 只是在等计算队列自己等的东西（主要是片元），即纯传递等待。合法去掉它的条件：VT 自己对片元的等待（按 draw 规则延后的那条）已经覆盖了计算队列等的那个片元点。可以做成新开关，但只覆盖约一半；另一半前面确实有写缓冲区的 dispatch，要证明 VT 不读那些缓冲区，得按地址范围跟踪。
102. **chain278（exp205，238.74 MHz，DDR 2750）：只去 VT←COMPUTE（`SKIP_PAIRS=4`）没有收益，加 `VT_SPLIT=1` 也没有；VT←FRAG 自己会在 draw 处重新串行，锚点是顶点 shader 写全局内存的 draw。VT 与片元重叠这条线的合法空间仍是 §87 的约 2%，关闭**（`tools/device/chains/chain278.sh`，`sgtotk/c278/`）。库已还原，dmesg 0。

     | 轮 | fps | `GPU_ACTIVE` / 百万三角形 |
     | --- | --- | --- |
     | b | 17.90 / 17.87 | 11.92 / 11.88 |
     | f（`SKIP_PAIRS=4`） | 17.95 / 17.91 | 11.84 / 11.92 |
     | g（`=4`，`VT_SPLIT=1`） | 17.70 / 17.91 | 11.87 / 11.84 |
     | s（`=6`） | 21.04 / 21.16 | 10.75 / 10.69 |

   - dg 诊断（`=4`、`VT_SPLIT=1`，每秒）：VT 的片元等待不再在 pass 开始发（0），改在 draw 发 628 次，其中顶点 shader 写全局内存的 draw 384 次，signal 处 397、命令缓冲结束 263。
   - 修好计数后（exp205），§101 里“没有新 dispatch”的 VT←COMPUTE 全部是命令缓冲里的第一次（`vtc=first` 每秒约 370，`nobuf` 为 0），§101 的“一半是纯传递等待”不成立。
   - 顶点 shader 为什么写内存：`sgtotk/spv` 里 107 个顶点模块有 23 个带存储缓冲写，例如 `0-53170306.spv`：先查一个地址到槽位的映射（查不到为 `0xFFFFFFFF`），再按条件把值写进 binding 21 或 17 的 `uint` 数组。这是重编译器模拟游戏的全局内存写，驱动在录制时不知道写不写。写之前片元没碰过全局内存的这类 draw 每秒约 169（`vsw none`），可以按 §87 的形状取消，但 §87 已测过全开只值约 2.6%。
   - 结论：原厂同频每百万三角形 10.8，主要不是靠重叠（§96：原厂重叠 1.15，我们 0.75），而是迭代器工作少（tiler 1.47 对 2.08，非迭代器时间也略少）。下一步转到 tiler 迭代器。
103. **计算 shader 的常量 UBO 读进 FAU 没有收益；`ATTR_ISSUE` 不是从计算 shader 来的**（chain279，exp206 `4ac561f`，`sgtotk/c279`，238.74 MHz、DDR 2750，dmesg 0，库已还原）。
   - 起因（离线）：同场景每帧我们对原厂（c278 b1 / b2 对 c255 v1 / v2）`ITER_TILER_ACTIVE` 1.69–1.75M 对 1.20–1.21M，`PRIMASSY_POS_SHADER_WAIT` 850–874k 对 701–709k，`ATTR_ISSUE` 2.60–2.67M 对 1.02M，`EXEC_MSG_STALLED_VARY` 3.94–4.07M 对 2.85–2.89M，`VARY_SLOT_32` 17.9–18.5M 对 16.3–16.7M；位置 shader 线程数和图元剔除计数两边一样。最热顶点 shader `6d3dd850` 回放 378 条、86 个块，大部分是重编译器模拟内存写的地址查找（地址由 `gl_VertexIndex << 5` 加 UBO 基址算出，逐顶点，挪不到 CPU）。片元 shader 按 prof178 采样加权每个约 1.1 条 `LD_PKA`，也不是 `ATTR_ISSUE` 的来源。`PAN_G2_UBO_PUSH` 只做片元和顶点，计算 shader 的 UBO 读全走 `LD_PKA`（TOTK 计算 SPIR-V 里 UBO 访问最多 163 处）。
   - exp206：`UBO_PUSH` 位 4（值 16）把计算 shader 里句柄和偏移都是常量的 UBO 读改成 FAU 字，计算队列在 dispatch 前（自己的屏障等待之后）拷贝，每次 dispatch 重设 FAU 指针。默认不开。
   - 正确性：8 进程负载下 m0–m8 各 0/4 失败；带 u（`UBO_PUSH=23`）回归 36/0；标题画面截图大小正常。诊断轮 34 个计算 shader：大的 4 个各提升 71–110 个读（约三分之一，其余是动态偏移），8 个没有 UBO 读。
   - 每帧（b1–b3 对 u1–u3，k）：`ATTR_ISSUE` 2640 / 2650 / 2620 对 2672 / 2599 / 2680；`COMPUTE_ACTIVE` 10277 / 10290 / 10257 对 10284 / 10030 / 10342；`ITER_COMP_ACTIVE` 1027 / 1032 / 1020 对 1020 / 996 / 1022；`LSU_ACTIVE` 748–753 对 764–786（+3%，命令流拷贝）；每千三角形 `GPU_ACTIVE` 28.32 / 28.29 / 28.38 对 28.30 / 28.37 / 28.53。fps b 17.66 / 18.32 / 17.53，u 17.61 / 18.23 / 17.98。
   - 结论：没有可测的变化，默认不开。多出的 `ATTR_ISSUE` 既不在片元 shader 的 `LD_PKA`，也不在计算 shader 的常量 UBO 读；剩下的候选是顶点 shader 里动态偏移的 UBO 读（逐顶点的二分查找，§59）和 IDVS 两个变体各自重复的读。`replay_nir` 修好读 exp204 之前的转储（`3b5910e`）。
104. **顶点 shader 的内存写只留在 IDVS 位置副本里：静态少很多，运行时没有变化**（chain280，exp207 `1e63ca8`，`sgtotk/c280`，238.74 MHz、DDR 2750，dmesg 0，库已还原）。
   - 起因：v15 的统一 IDVS shader 把整个顶点 shader 复制三份（位置、attrib、varying），各自的输出写在各自副本里，但内存写和原子操作是副作用，三份都留着。TOTK 的顶点 shader 每个顶点查地址表、按条件写模拟内存，位置调用和 varying 调用各做一遍。
   - exp207：`PAN_G2_IDVS_STORE_POS=1`（默认 0，进编译器缓存 key）把 `store_global` / `store_ssbo` / image 写和结果没用到的原子操作从 varying、attrib 副本里删掉，只为它们算的部分随之被 DCE；输出写（`pan_nir_lower_vs_outputs` 生成的、带 `ESTREAM` / `ISTREAM` 访问提示的 `store_global`）不动。第一版没排除输出写，回放里 varying 的 `STORE.i128` 全没了，改后 5 个输出写都在。
   - 回放（c212 / c214 / nir 顶点语料）：`6d3dd850` 378 → 313 条，ls 51 → 37；`8b9fe75f` 2216 → 1583，ls 212 → 128；`45182217` 2622 → 1861，ls 250 → 150；没有 IDVS 内存写的三个不变。
   - 正确性：8 进程负载 m0–m8 各 0/4 失败；带 i 回归 36/0；截图大小正常。
   - 每帧（b1–b3 对 i1–i3，k）：`ATTR_ISSUE` 2655 / 2639 / 2683 对 2704 / 2645 / 2712；`ITER_TILER_ACTIVE` 1746 / 1726 / 1749 对 1765 / 1723 / 1771；`PRIMASSY_POS_SHADER_WAIT` 866 / 867 / 881 对 883 / 865 / 886；发射 144.6 / 143.4 / 146.7M 对 147.1 / 143.7 / 147.5M；每千三角形 `GPU_ACTIVE` 28.40 / 28.21 / 28.58 对 28.33 / 28.35 / 28.27。fps b 18.10 / 17.92 / 17.88，i 17.80 / 18.18 / 17.80。
   - 结论：没有可测的变化，默认不开。被删的部分（地址查找的慢路径、按条件写）运行时多半不走，静态计数高估了它；顶点 shader 的指令在整帧发射里本来就很少（每帧约 99 万顶点，对 1.45 亿发射槽）。`ATTR_ISSUE` 的来源在顶点、片元、计算三处的常量读和这条副作用路径上都没找到，这条线到此为止，不再在 shader 侧找 `ATTR_ISSUE`。
105. **系统调频下复测：现在的默认驱动比原厂慢约 2.7%，用的 GPU 频率高约 12%**（chain281，exp207 默认值，GPU、DDR 都不锁，`sgtotk/c281`，dmesg 0，库已还原）。
   - fps（每轮 40 s 采样，括号里是平均 GPU 频率）：我们 b1 22.81（401 MHz）、b2 22.25（387）、b3 22.68（366），平均 22.58；原厂 v1 23.39（337）、v2 23.60（362）、v3 22.61（322），平均 23.20。预热轮 22.77（380）对 23.71（335）。
   - §69（exp185）那次是 23.73 / 23.20 对 23.49 / 22.72，持平；今天同日差 2.7%，在两次测量的波动范围边上，但频率差是稳定的：调频器给我们的频率每轮都比原厂高 30–80 MHz。也就是同样帧率下我们更耗电，和锁频下每三角形 `GPU_ACTIVE` 多约 10% 一致。
   - 结论：HANDOFF 里“系统调频下已经持平”改成“差 0–3%，GPU 频率高约 12%”。
106. **用现在的默认驱动重新采片元样本：剩下的指令开销分散，没有单项超过约 1% GPU 时间的目标**（chain282，exp207 默认值，系统调频，`sgtotk/c282/prof`：291 个二进制，22.27 fps，dmesg 0）。
   - 加权静态构成（`analysis/unitsrc.py`，按各 shader 采样份额加权）：FMA 单元 39.1%（`FMA.f32` 15.2%、`FMUL.f32` 12.8%、`FADD.f32` 5.6%），CVT 25.4%（`MOV` 5.7%、`MOV_IMM` 3.7%、`JUMP` 2.7%、`BRANCH` 2.3%、`FMIN` / `FMAX` 2.3%、`CSEL` 2.0%、`NOP` 1.1%），消息 13.6%，SFU 3.3%，解不出的 18.6%（二进制里代码后面的数据也被当成指令，静态统计的上限）。
   - `MOV` 来源（`analysis/movsrc.py`）：立即数装寄存器 4.1%，纹理坐标 staging（`TEX_SINGLE` 2.5%、`TEX_FETCH` 1.3%），`BLEND` staging 0.8%，其余 1.5%。prof178 里最热的拷贝 shader `705ed879` 那三条 `MOV` 现在已经没有（`PRELOAD_DIRECT` 之后同类 shader 回放是 5 条：`MOV` 装 alpha 常数、`ATEST` 直接用 r0）。
   - `FMUL` 多不是没融合：bifrost 的选项已开 `nir_float_muladd_support_fuse`，片元 SPIR-V 123 个里只有 8 个带 `NoContraction`；剩下的 `FMUL` 结果另有非加法用途。
   - 结论：按 §74 每 1M 发射约值 0.026M GPU 周期，这几类每类全消掉也只值约 1–1.5%（`MOV_IMM`、纹理 staging），要动寄存器分配 / 立即数分配。锁频下剩下约 10% 的差距分散在片元指令、VT 段和队列重叠上，没有一个已知的单点能拿回大头。
107. **更正 §106：静态加权构成不能用来排片元的下一项；`PAN_G2_ISEL` 位 21 只少 0.19%，不单独上机**（离线，`sgtotk/c282/prof`、TOTK 回放语料）。
   - §106 的 `MOV_IMM` 3.7%、`JUMP` 2.7% 大多不执行：每个片元 shader 在 `BLEND.end` 后面都有 `va_lower_blend` 加的 blend shader 入口两条（`MOV_IMM r16, 0`、`BRANCHZ` 跳 blend shader），固定功能混合时线程在 `BLEND.end` 就结束了。最热的三个小 shader（`239dfd50` 15.8%、`dad1e3d8` 8.1%、`bfd6f37c` 6.8%，共约 31% 的采样）里的 `MOV_IMM`、`JUMP` 全是这两条。`?` 18.6% 是补齐到 128 字节的零字（§79 已记）。`unitsrc.py` 把每个 shader 的采样平均摊到补齐后的长度上，`movsrc.py` 用采样乘静态条数，两者都不是执行条数。大 shader 里的 `MOV_IMM`（`bef3661f` 672 字里 52 条）多在不走的提前退出路径上（§79）。
   - 所以 §106 的“每类全消值约 1–1.5%”不成立：那是把 §74 的发射单价用在片元发射上，而 §85 已说明片元阶段只差 2%，多出的发射几乎不变成时间。片元编译器这条线以后只按“最热的小 shader 每个片元实际执行的条数”排（小 shader 静态即执行）；这三个分别执行 5、11、约 21 条，`239dfd50` 的 `MOV r11, 常数`（凑 `BLEND` 的 alpha）和 `dad1e3d8` 的两条 `BLEND` staging `MOV` 是仅有的可省项。
   - `PAN_G2_ISEL` 位 21（`787d976`，默认关）：寄存器分配后，块内一条寄存器拷贝的目标已持有源的值时删掉（按拷贝链记等值类，遇到写和 `BLEND` 清掉），针对几次取样共用坐标分量时重复的 staging 拷贝。回放（默认 655615 对加位 21，163 个文件，12 个两边都失败的旧转储除外）67935 → 67807 条（−0.19%），13 个 shader 变少（`fs-16` −27、`fs-57` −16、`fs-48`/`62`/`68`/`69`/`70` 各 −12），没有变多。剩下的坐标 staging 拷贝是不同的值搬进连续寄存器，不是重复拷贝。上面三个最热的 shader 不受影响。−0.2% 低于 A/B 能分辨的量，不单独上机，放进 §108 的叠加测试。
   - 计算 shader（c282 的 34 个二进制，静态 37758 条）：`BRANCH` 6749、`MOV_IMM` 3361、`ICMP` 3321、`IADD_IMM` 3251、`MOV` 3138、`LD_PKA` 2226、`LEA_PKA` 1748，最大的 `93e316d4` 8824 条、`BRANCH` 1504，几乎都是重编译器模拟内存的整数地址逻辑。没有运行时剖析就看不出哪些路径执行；§103 已说明静态少三分之一的常量读也不改变 `COMPUTE_ACTIVE`。§85 里 compute 迭代器我们 1.02M、原厂 1.29M，按迭代器时间我们不慢，所以不为计算 shader 做剖析工具。
108. **默认关、单独不亏的五项叠加：每三角形 `GPU_ACTIVE` −1.9%，4 对全低，改为默认（exp209）**（chain283，exp208 `787d976`，`sgtotk/c283`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - s = `PANVK_G2_FINISH_NOFLUSH=1`、`PANVK_G2_PROMO_REUSE=1`、`PAN_G2_IDVS_STORE_POS=1`、`PAN_G2_UBO_PUSH=23`、`PAN_G2_ISEL=3899647`（默认 655615 加位 15、16、20、21）。位 15、16、21 之前没上过机。8 进程负载下 `vulkan_unatt` 模式 0–8 各 4 次 0 失败，回归 36/0。
   - 每三角形 `GPU_ACTIVE`（千周期）：b 28.55 / 28.36 / 28.52 / 28.65（28.52），s 28.02 / 28.31 / 27.92 / 27.65（27.98，**−1.9%**），s 最高的一轮也低于 b 最低的一轮。fps：b 18.72 / 18.71 / 18.52 / 18.25（18.55），s 19.06 / 18.83 / 18.54 / 18.85（18.82，+1.5%）。
   - 每帧计数器（b 对 s 平均）：`CACHE_FLUSH_CYCLES` 236k → 170k（−28%，`FINISH_NOFLUSH`），`LSU_ACTIVE` 758k → 715k（−6%，`PROMO_REUSE`），`ITER_TILER_ACTIVE` 1.748M → 1.704M（−2.5%），`COMPUTE_ACTIVE` 10.39M → 10.19M（−1.9%），`ATTR_ISSUE` 不变（2.67M），发射不变（145M），`FRAG_ACTIVE` 不变。各项单测都在噪声内（§98、§99、§103、§104、§107），合起来超过噪声；收益在前端和 VT / 计算这边，不在片元发射。
   - 五项改为默认，构建 exp209（`3ad231b`）；chain284 用默认值复核（回归、负载测试、TOTK 对 exp208 默认、LOR）。
109. **exp209 默认值复核：每三角形 `GPU_ACTIVE` −1.5%，3 对全低；LOR 正常**（chain284，exp209 `3ad231b` 对 exp208 默认，`sgtotk/c284`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 不设任何属性：8 进程负载下 `vulkan_unatt` 模式 0–8 各 4 次 0 失败，回归 36/0。
   - 每三角形 `GPU_ACTIVE`（千周期）：o（exp208 默认）28.27 / 28.48 / 28.40（28.38），n（exp209 默认）27.93 / 27.89 / 28.04（27.95，**−1.5%**）。每帧 `GPU_ACTIVE` 10.01M → 9.73M（−2.8%）。fps o 18.48 / 18.57 / 18.43（18.49），n 18.99 / 18.31 / 18.78（18.69，+1.1%）。`CACHE_FLUSH_CYCLES` 237k → 171k，`LSU_ACTIVE` 763k → 712k，`ITER_TILER_ACTIVE` 1.754M → 1.693M，`COMPUTE_ACTIVE` 10.44M → 10.14M，和 §108 一致。
   - LOR（`LOR_DDR=1`，979.2 MHz）：59.99 / 59.99 fps，封顶。截图大小正常（7.4–8.2 MB，没有黑屏），这一轮没有逐张目视检查。
   - 拉取截图时 adb 断线（单张约 8 MB，直连很慢），以后拉 `c*` 目录一律 `--exclude=*.png`，要看截图单独取一张。
110. **系统调频下 exp209 对原厂：慢约 1.0%（§105 的 exp207 慢 2.7%），GPU 频率仍高约 12%**（chain285，GPU、DDR 都不锁，`sgtotk/c285`，dmesg 0，库已还原）。
   - fps：exp209 23.42 / 21.99 / 23.02（22.81，预热轮 23.43），原厂 22.78 / 23.06 / 23.32（23.05，预热轮 23.20）。`gpu_mhz` 我们 366–415，原厂 323–378。
   - 单轮噪声约 ±3%（b2 21.99），三轮平均的差在噪声内；频率差和 §105 一样，同频下的工作量差距（§109 后约 9%）还在。
111. **`LINK_VARY`+`VARY_NOFS`、`CLEAR_MERGE` 在 GPU 满载时也没有收益，默认不开**（chain286，exp209，`sgtotk/c286`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原）。
   - 两组一起开：8 进程负载下 `vulkan_unatt` 模式 0–8 各 4 次 0 失败，回归 36/0。
   - fps：b（默认）18.12 / 18.38 / 18.20（18.23），l（`PAN_G2_LINK_VARY=1`、`PANVK_G2_VARY_NOFS=1`）17.77 / 17.31 / 18.01（17.70，−2.9%），c（`PANVK_G2_CLEAR_MERGE=1`）18.25 / 17.98 / 17.51（17.91，−1.8%）。单轮 fps 噪声约 ±3%。
   - 每三角形 `GPU_ACTIVE`（千周期）：b 27.75 / 27.93 / 27.89（27.86），l 27.81 / 27.90 / 28.10（27.94，+0.3%），c 27.42 / 27.60 / 29.86（c3 那轮 `fps_min` 只有 9.70，是离群值；前两轮 −1.3%，样本太少，不作结论）。`ITER_TILER_ACTIVE`、`VARY_SLOT_32` 每三角形也不变：exp82 时 `LINK_VARY` 让 tiler 少 11%，现在的驱动上这部分没有了。
112. **LOR 改成 `frame_rate=120` 后，979.2 MHz 下两边都约 61 fps，GPU 只忙约 90%，fps 分不出高低；每帧 `GPU_ACTIVE` 我们多约 1%**（chain287，exp209 对原厂，`LOR_DDR=1`，`sgtotk/c287`，dmesg 0，`settings.ini` 和库已还原）。
   - 游戏日志确认设置生效：`native_target=120`，`refresh_hz=120`，`requested_vsync=true`。
   - fps：exp209 61.14 / 61.08 / 61.07，原厂 60.47 / 60.85 / 61.07。只有第一轮（exp209 预热轮）跑到 68.63，GPU 100% 忙，`gpufreq_top` 979 MHz；其余各轮 GPU 忙 88–91%，`gpufreq_top` 平均 854–946 MHz。卡在 61 的原因没有定论：vsync 落到每两次刷新一帧，或 top 时钟降低；chain288 关 vsync 并锁 top 时钟再测。
   - 每帧 `GPU_ACTIVE`（M 周期）：exp209 14.34 / 14.50 / 14.53（14.46），原厂 14.24 / 14.36 / 14.30（14.30），+1.1%。发射 415M 对 381M（+9%），`FRAG_ACTIVE` 209M 对 186M（+12%）。按 14.3–14.5M 算，979.2 MHz 的上限约 68 fps，要到 120 fps 需要约 1.7 GHz，超过这块 GPU 的最高档 1593.6 MHz。
113. **LOR 在 GPU 满载和系统调频两种条件下都和原厂持平**（chain288，exp209 对原厂，`frame_rate=120`，`sgtotk/c288`，dmesg 0，`settings.ini` 和库已还原并核对）。
   - GPU 满载（`vsync=0`，核心和 top 时钟锁 979.2 MHz，DDR 最高档）：exp209 69.29 / 68.89 / 68.61（68.93），原厂 69.06 / 69.24 / 64.20。原厂第三轮计数器窗口里 GPU 只有 873 MHz 在忙（约 89%），不是满载，不计入；前两轮平均 69.15，我们 −0.3%。每帧 `GPU_ACTIVE` 14.20M 对 14.16M（锁频满载时它就是频率 ÷ fps，不是另一份证据），每帧三角形 318k 对 318k。发射仍多 9%（415M 对 381M），`FRAG_ACTIVE` 多约 13%（210.5M 对 186.6M），都没有变成 GPU 时间。
   - 系统调频（`vsync=1`，什么都不锁）：exp209 59.39 / 58.27（58.83），原厂 58.75 / 58.88（58.82）。两边 GPU 都停在 979 MHz 且 100% 忙，DDR 平均 6.7–7.9 GHz（满载组 9.6 GHz），每帧 `GPU_ACTIVE` 涨到 16.5–16.8M：DDR 低一档，同样的帧多花约 17% 的 GPU 周期。系统没有把 GPU 升到 979 MHz 以上。
   - §112 里 vsync 开、锁频时的 61 fps：关 vsync 并锁 top 时钟后回到约 69，是这两项之一造成的，没有分开测。两个驱动一样，不是驱动问题。
   - n1 截图目视检查：画面正常，HUD 显示 69 fps、GPU 100%。
114. **TOTK 同日基线：锁 238.74 MHz 时我们每三角形 `GPU_ACTIVE` 比原厂多 10.5%，fps 少 12%**（chain289，exp209 对原厂，ABBA 各 4 轮，`sgtotk/c289`，DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库已还原；拆分用 `tools/analysis/gapsplit.py`）。
   - fps：exp209 18.02 / 18.16 / 18.19 / 18.00（18.09），原厂 20.18 / 20.64 / 21.20 / 20.27（20.57）。
   - 每三角形 `GPU_ACTIVE`（千周期 / 千三角形）：27.93 / 27.98 / 28.03 / 27.92（27.96）对 25.32 / 25.33 / 25.08 / 25.47（25.30），+2.67。四轮内波动约 ±0.2%（原厂 ±0.8%），之前“约 9%”是跨日期的数，以这里为准。
   - +2.67 的拆分：片元迭代器 +0.72，tiler +1.32、compute −0.85（合计 +0.47），迭代器重叠少 +0.91，没有迭代器在跑 +0.56。换一种分法：片元迭代器没在跑、但有 tiler / compute 在跑的时间是 5.89 对 4.50（+1.39，占一半），片元 +0.72，无迭代器 +0.56。
   - 比例（每三角形，我们对原厂）：发射 +22%，CVT +64%，`ATTR_ISSUE` 2.51 倍，`LS_MEM_READ_SHORT` 1.60 倍，`LSU_ACTIVE` +77%，`CACHE_FLUSH_CYCLES` +21%（exp194 时 +64%），`PRIMASSY_POS_SHADER_WAIT` +16%（exp194 时 +21%），`FRAG_ACTIVE` +3.3%。
   - 系统调频那组（c285，同样按三角形）：`GPU_ACTIVE` +16.6%，但那里我们的 GPU 频率高 12%、DDR 不锁，等内存的周期跟着频率涨，不能和锁频的数直接比。
115. **写存储缓冲时把边界检查读的缓冲大小搬进 FAU：计算迭代器 −3.5%，`GPU_ACTIVE` 不变；原厂的 `LD_CHECKED` 对命中缓存的读没有好处，只有写快**（chain290、chain291，exp210 `6400457`，`sgtotk/c291`，238.74 MHz、DDR 2750，`skipped` 全 0，dmesg 0，库已还原）。
   - 起因：chain290 抓到原厂在 TOTK 里编出的 shader（`tools/work/vsnap290`，用 `vshader.py` 切开反汇编）。原厂用 `LD_CHECKED` / `ST_CHECKED`，由硬件查描述符边界；我们写存储缓冲时先用 `LD_PKA` 读表 62 里的大小，再用软件比较。
   - exp210：`PAN_G2_UBO_PUSH` 位 5（值 32）让 CPU 把这些大小填进 FAU。`tools/vulkan_robust.c` 检查越界读写：exp209（23）、exp210（55）和原厂都通过。回归 36 / 0。
   - fps：b（23）17.96 / 18.18 / 19.11，s（55）17.84 / 17.59 / 18.03。每千三角形 `GPU_ACTIVE` 27,943 → 27,821（−0.4%，在噪声内），`ITER_COMP_ACTIVE` 2840 → 2740（−3.5%），`ATTR_ISSUE` −1.9%，`LS_MEM_READ_SHORT` −2.0%。默认不开。大小读在提升预算里排最后，FAU 已满的 shader（`23064df3`、`4e01b03c`，fau=128）可能先丢掉它们（没有在二进制里核对），所以这是下限。
   - `tools/vulkan_bufbench.c`（979.2 MHz，减去空循环后每个 warp 每次访问的 ns，我们对原厂）：`ubo_chain` 0.326 对 0.335，`ubo_four` 0.44 对 0.43，`ssbo_chain` 0.195 对 0.19，`ssbo_four` 0.28 对 0.286，`store` 0.59 对 0.32–0.34，`store_four` 0.91 对 0.53–0.56。`UBO_PUSH=55` 和 robust 开关都不改变结果。基准只覆盖命中缓存的访问。
   - 结论：换成 `LD_CHECKED` 对读没有收益；写约慢 70%，按每帧约 62 万次 LS 写算，TOTK 里上限约 1.5%。`LD/ST_CHECKED` 这条线关闭。
   - 同时从旧数据里看到的差别：（a）`ITER_TILER_ACTIVE − TILER_ACTIVE` 每千三角形我们约 1,090，原厂约 160。但我们的计算迭代器同时少 850，tiler 加 compute 合计只多 470（§114），大半是 §58 说过的归因差别，不能把 930 当成可以省下的时间。我们自己各轮之间，片元重叠越多这个数越大（`LAZY_WAITS` 约 0.82–0.86k，重叠轮约 1.40k），像是顶点和片元在抢核心。（b）86 / 117 个顶点 shader 在写完位置之后又有属性读取，平均 59% 的代码在位置写之后；这不是每次调用多读：原厂的程序同样按输出掩码（FAU `u232`）分成 varying 和位置两段，每次调用只跑需要的那段，所以把属性读取提到开头没有意义。（c）原厂 2760 条分支没有一条带 reconverge（flow=10），我们 6204 条全带（§116：没有代价）。
116. **分支基准：分支上的 reconverge 没有可测的代价；差距来自把 if 摊平成 select**（exp211、exp212，`vulkan_bufbench` 的 `br_*` / `ladder_*`，979.2 MHz，两轮；结果哈希在所有驱动和设置间相同，dmesg 0）。
   - `PAN_G2_ISEL` 位 22（值 4194304，分支不带 reconverge）：`br_uni` 0.795 / 0.795 → 0.815 / 0.922，`br_div` 0.794 / 0.887 → 0.827 / 0.847 ns。没有变快，默认不开。
   - 从原厂的 pipeline cache 取出同一个 shader 的机器码（`tools/analysis/mbs.py`）：原厂把 6–9 条指令的分支体留作分支，我们全摊平成 `CSEL`，每个 warp 两边都跑。
   - `PAN_G2_SELECT_LIMIT` 位 8–15 是顶点 / 计算 shader 的摊平上限（exp212，默认 0 = 64）。ns（两轮）：

     | 用例 | 默认 64 | 1 | 4 | 8 | 16 | 原厂 |
     | --- | --- | --- | --- | --- | --- | --- |
     | `br_uni` | 0.800 / 0.807 | 0.539 / 0.533 | 0.564 / 0.541 | 0.541 / 0.521 | 0.793 / 0.812 | 0.454 / 0.441 |
     | `br_div` | 0.914 / 0.828 | 0.299 / 0.302 | 0.303 / 0.303 | 0.304 / 0.281 | 0.814 / 0.782 | 0.156 / 0.153 |
     | `ladder_uni` | 0.533 / 0.489 | 0.342 / 0.336 | 0.346 / 0.347 | 0.338 / 0.318 | 0.313 / 0.298 | 0.204 / 0.198 |
     | `ladder_div` | 0.445 / 0.434 | 2.228 / 2.043 | 2.040 / 2.237 | 1.839 / 1.792 | 1.349 / 1.408 | 2.067 / 2.059 |

   - 两面都有：分支体长或条件一致时留分支快（8 时 `br_div` 约 2.9 倍）；十段短分支体、条件发散时（`ladder_div`）摊平快约 4 倍，原厂在这里和我们的低上限一样慢。所以不能凭基准改默认，要看 TOTK（chain292）。
117. **`PAN_G2_SELECT_LIMIT` 在 TOTK 里没有收益**（chain292，exp212 `ed27c30`，`sgtotk/c292`，238.74 MHz、DDR 2750，`skipped` 全 0，dmesg 0，库已还原；带 t 的回归 36 / 0）。s = 2048（顶点 / 计算 shader 上限 8），t = 2056（片元也是 8）。
   - fps：b 18.59 / 18.82 / 18.12，s 18.14 / 18.00 / 17.55，t 18.71 / 18.95 / 17.78。
   - 每千三角形 `GPU_ACTIVE`（k）：b 27.82 / 27.84 / 27.98（27.88），s 28.15 / 27.94 / 28.70（28.27，+1.4%），t 28.06 / 27.88 / 28.37（28.10，+0.8%）。两组的第三轮都偏高，其余在波动内。
   - 指令计数几乎不动：发射 +0.3% / −0.3%，CVT +0.4% / −0.3%，`COMPUTE_ACTIVE` +0.2% / +0.3%，tiler 迭代器 +0.4% / 0.0%。所以 §116 的基准差距不代表 TOTK 的热路径。默认不变。chain294（exp213，`sgtotk/c294`，两种设置各导出一次加载的二进制）：293 个 shader 里只有 11 个不同（顶点 0 / 119，片元 7 / 140，计算 4 / 34），开关生效了，但 TOTK 的 shader 里几乎没有会被这个上限影响的 if。
118. **组内队列优先级没有作用；锁 GPU 频率的 TOTK fps 会被后台负载抬高**（chain293，exp213 `3298fc9`，`sgtotk/c293`，238.74 MHz、DDR 2750，`skipped` 全 0，dmesg 0，库已还原；带 t 的回归 36 / 0）。s = `PANVK_KBASE_QUEUE_PRIO=31`（顶点优先），t = 3871（顶点和计算优先）。
   - 每千三角形 `GPU_ACTIVE`（k）：b1 / b2 27.78 / 27.76，s 27.90 / 27.77 / 27.76，t 27.62 / 27.89 / 27.75。tiler 迭代器 4.83 / 4.83，s 4.84 / 4.86 / 4.81，t 4.80 / 4.86 / 4.81。fps b1 / b2 18.68 / 18.40，s 18.62 / 18.16 / 19.11，t 18.13 / 18.77 / 18.22。默认不变，顶点和片元抢核心的猜测没有得到支持。
   - b3 作废：fps 21.68，`GPU_ACTIVE` 的频率从约 180 涨到 207 MHz，每千三角形 28.53k。日志里每帧 draw、pass、dispatch、上传量和其他轮相同，等 GPU 从 9.9 涨到 15.8 ms / 帧，其余时间从约 44.6 降到 30.2 ms / 帧，从约第 57 秒开始。logcat 显示同一时段 Google Play 正在后台更新应用；推断是后台负载抬高了 CPU 频率（没有记录频率，未证实）。把 b3 算进平均会让 s、t 看起来有约 1% 的收益。
   - 这和 §91 相符：锁 GPU 频率时 fps 还受 CPU 调频器影响。A/B 以每三角形 `GPU_ACTIVE` 为准；某轮 `GPU_ACTIVE MHz` 明显偏离同组时先查后台活动，不计入。
119. **原厂每个 tiling pass 画之前跑一个 pilot 计算任务；照做在片元侧估计只值约 1%，varying 打包不值得做**（离线，c282、c289、chain290 的数据，没有上机）。
   - 证据一，命令流（`tools/analysis/vtcompute.py`）：原厂 VT 环里每个 pass 的第一个 draw 之前有一个 `RUN_COMPUTE`，1–6 组 × 16 线程，没有 FAU，带 4 张资源表。组数不等于 draw 数（1 组对 40 个 draw，6 组对 33 个，3 组对 3–7 个）。它的描述符在临时命令内存里，快照时已被覆盖，所以没有直接看到它跑的程序。
   - 证据二，原厂 pipeline cache（`mbs.py` 看 `br_uni`）：除主程序外还有一段 12 条的程序，读内存、算掩码和循环条件，写两次内存；主程序直接用 FAU 字做分支条件。这和 §2.1 时的推测（片元 FAU 由 GPU 写入）一致。两条证据合起来说明是 pilot，但 TOTK 里它具体预计算了什么还没看到。
   - `tools/analysis/uniops.py` 用线性数据流数我们二进制里只依赖 FAU 和常量的指令（不算 `MOV`，下界）：顶点 5.7% 加 0.6% 读，片元 7.3% 加 1.0%，计算 2.4% 加 2.5%（静态条数）。对照：`8c79b82e` 数出 12 条，和人工读的一致。
   - 片元按采样数加权：9.8M / 351M = 2.8%。351M 是静态条数 × 采样，实测每帧只发射 143M，按同一比例折算约 4M，再按 §74 的单价（每 1M 发射约 0.026M 周期）约 0.10M / 9.78M ≈ 1%；不折算是 2.5%。最大的一项 `a86ea5d0` 占其中 22%，它的 1259 条里 1231 条在分支之后，多半不全执行。这里没有计入延迟，也没有给顶点和计算 shader 加权。
   - §115（a）再更正：原厂计算迭代器多出的 0.85k / 千三角形里至少有一部分是 pilot，不是顶点工作。所以“tiler 多、compute 少”不能全当归因差别，tiler 迭代器多的 1.32k 里有多少是真的，目前分不开。
   - varying 打包：`e7501b02` 对 `0x800000022980`，我们每个顶点写 4 × 128 位 varying，原厂写 96 + 128 + 128 位，正好等于去掉常量分量后的 11 个分量。`LS_MEM_WRITE_SHORT` 每帧 400k 对 228k，至少有一部分来自这里。但多出的 17 万条分到 16 个核约 1.1 万周期，只占每帧的约 0.1%；`VARY_SLOT_32` 我们比原厂少 4%；exp82 的 `LINK_VARY` 让顶点核心时间少 36% 时 `GPU_ACTIVE` 也不变。不做。
120. **顶点侧的 uniform 计算也只占位置着色的 5.4%，pilot 不做；每个 pass 的 GPU 固定开销已经和原厂一样，录制 CPU 时间多 70%**（chain295、chain296，exp213，dmesg 0，频率和库已还原）。
   - chain295（系统调频，22.53 fps，`sgtotk/c295`，`PANVK_G2_VS_PROFILE=5` 加 `PANVK_G2_DUMP_BIN=1`，`vsweight.py`）：20 s 里按顶点数加权，位置部分平均 141 条，其中只依赖 uniform 的 7.6 条（5.4%，含 1.57 条读）。静态条数，循环按一次算，顶点数是 draw 的顶点 × 实例，没扣顶点复用。62% 的顶点来自 `96acedc9`（62 条，0 条 uniform）；`a091dcb3` 和 `210a13a2` 各占 2.2% 的顶点，却占 15.8% 和 13.8% 的指令。加上片元侧约 1%（§119），不值得写 GPU 预计算流程。
   - chain296（979.2 MHz，`vulkan_tiles` 64×64、每帧 600 个 pass、1000 帧，各两轮）：

     | | 我们（有 / 无 pass 间屏障） | 原厂（有 / 无） |
     | --- | --- | --- |
     | 每 pass GPU 时间 | 5.46、5.43 / 5.42、5.43 µs | 5.48、5.20 / 5.36、5.38 µs |
     | 每 pass 录制 CPU 时间 | 12.4、12.6 / 10.0、10.2 µs | 7.3、7.4 / 6.3、5.9 µs |

     2.01 时 GPU 是 13.2 对 5.4 µs，这一项已经追平。每个 tiler job 的 `ITER_TILER_ACTIVE` 1294–1306 对 1207–1286，其中 tiler 空闲的约 20 对 27–32，两边一样。所以 TOTK 里 tiler 迭代器多出的空转不是 pass 固定开销，只在真实的顶点负载下出现。
   - 录制时间的差距和 §90 的记录一致（TOTK 里驱动每帧 10.0M 条指令对 1.9M，约多 0.5 ms）。锁频下它不影响帧率（§91），系统调频下没有单独测过。
   - `FRAG_MAIN_PASS_STALLED_BY_PRE_PASS` 0 对 641 万是原厂开 HSR 的结果，§18、§19、§30–§32 已测过，不重开。
121. **更正 §119、§120 的 uniform 占比（旧工具漏了循环）；最长的两个顶点 shader 合计最多值约 1%；编译选项和第四个硬件队列都不值得做**（chain297，exp214，`sgtotk/c297`，238.74 MHz、DDR 2750，窗口内 `skipped` 全 0，dmesg 0，库和频率已还原）。
   - **更正**：`uniops.py` 的线性数据流在循环和汇合处放弃，漏掉了重编译器模拟 guest 内存的查表（二分查找，地址只依赖 uniform）。新的 `analyse_cfg` 按控制流图算：顶点位置段按顶点加权 5.4% → **16.6%**，计算（静态条数）4.9% → **22.2%**，片元按采样加权 3.0% → **3.8%**，其中读 0.61M → 1.50M 次 / 帧（静态 × 采样，没折算）。
   - 最重的两个顶点 shader 和原厂对应程序（原子操作数相同，14 和 12）：`a091dcb3` 对 `0x800000096000`，`210a13a2` 对 `0x800000072000`。`a091dcb3` 的位置段 1023 条对 748 条，全部 1800 条里另有 777 条是 varying 段，原厂那个程序没有。查表结构一样，原厂也没有把查表提前，只把地址和条件提前算进了 FAU。
   - 定价用新开关 `PANVK_G2_SKIP_VS_HASH` / `_HASH2`（只测量，按哈希丢掉 draw）。s = 丢掉上面两个（每帧约 2 个 draw），t = 丢掉 `16c6d19b`（每帧约 7 个 draw）。每帧（k，两轮）：

     | | b | s | t |
     | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 9642 / 9688 | 9582 / 9526（−0.6% / −1.7%） | 8671 / 8793 |
     | `ITER_TILER_ACTIVE` − `TILER_ACTIVE` | 389 / 372 | 395 / 392 | 394 / 421 |
     | `ATTR_ISSUE` | 2629 / 2646 | 2577 / 2564 | 2005 / 2035 |
     | `LS_MEM_READ_SHORT` | 2582 / 2598 | 2536 / 2526 | 1483 / 1503 |
     | `LS_MEM_WRITE_SHORT` | 396 / 397 | 393 / 393 | 172 / 173 |

     s 连同这两个 draw 的三角形一起去掉才少约 1.1%，所以把查表提前算的收益不到 1%；tiler 空转也不是它们造成的。t 的画面内容变了（截图 2.2 MB 对 6.8 MB），后面的延迟光照跟着变便宜，少掉的 10% 不能算成 `16c6d19b` 的价格。能确定的是位置：这 7 个 draw 带走了 `LS_MEM_WRITE_SHORT` 的 224k、`LS_MEM_READ_SHORT` 的约 1.1M、`ATTR_ISSUE` 的约 0.6M 和一半的 `PRIM_VISIBLE`，顶点和片元各占多少没有分开。它和原厂程序的相似度只有 0.51，配对不牢。
   - 片元里 uniform 读最多的 `23064df3`（1016 条，`LD_PKA` 44 处）对原厂 `0x80000007e000`（1022 条，`LD_CHECKED` 37 处）：大小和读的次数差不多（按内容相似度 0.24 加原子操作、写的个数配对，不牢）。推断：原厂的读不走属性单元，`ATTR_ISSUE` 的差距有一部分只是计数归属，§88 按它折算的 2.5% 可能偏高；没有用计数器核实。
   - **pilot 的结论仍是不做**。顶点侧只有最长的两个 shader 上机定过价（< 1%）；片元侧仍是静态估算，按新工具 3.8%，折算成实际发射约 1.5%，上限 3.6%。计算侧没有单独定价；我们的 `ITER_COMP_ACTIVE` 比原厂少（§114）。
   - **编译选项**：`vulkan_tiles` 600 pass 的录制时间（三轮中位数，ms）默认 `-O2` 6.94、armv9 `-O2` 6.98、armv9 `-O3` 7.32、原厂 4.21。默认不变。Mesa 的 `meson.build` 拒绝 LTO，没有绕过。
   - **第四个硬件队列**：原厂 `ring-5ff7ba5000` 上的 1133 个 `RUN_COMPUTE` 全是同一段 26 条的拷贝程序，即缓冲拷贝单独一个队列。我们每帧约 30 次拷贝（§2.58）和计算同队列。拷贝单独一个队列值多少没有定价：§102 去掉 VT←COMPUTE 没有收益，但那时拷贝仍排在 COMPUTE←FRAG 的等待后面，不是同一件事。要加第四个子队列，改动大，先不做。同一快照里 VT 环的 2762 个 `RUN_FULLSCREEN` 是解码器卡在一个循环里重复输出，不是真实次数。
122. **tiler 空转不是命令流拷贝造成的；原厂每 pass 的计算任务是 pilot 分发器，已确认**（离线，`lsuidle.py`，c259、c279–c297 各轮）。
   - 要验证的假设：原厂用计算任务填 FAU，我们在 tiling 期间用命令流逐 draw 拷贝（`LSU_ACTIVE` 每帧 705k 对 403k），tiler 迭代器因此空转。
   - 原厂 VT 环 `RUN_COMPUTE` 的两段程序（`0x800000009e00`、`0x800000005380`）：按序号从表里读一条记录，检查标志和数量，取出程序地址和参数后 `JUMP` 过去。它跑的是每个 draw 自己的程序，不是拷贝。和 §119 的第二段程序合起来，pilot 可以确认。
   - 每千三角形（`LSU_ACTIVE` / 空转 `ITER_TILER_ACTIVE − TILER_ACTIVE`）：c259 默认 2141–2168 / 1050–1085，`UBO_PUSH=0` 1089–1121 / 1281–1344；c284 exp208 2162–2166 / 1053–1081，exp209 2039–2050 / 1096–1121；原厂 1139–1154 / 158–162。拷贝少了，空转不降反升（`UBO_PUSH=0` 时顶点 shader 自己的读也变多，只作旁证）。假设不成立。
   - tiler 空转（每千三角形多约 930）的来源仍然不知道。已排除：每 pass 固定开销（§120）、最长的两个顶点 shader（§121）、命令流拷贝（本节）、队列优先级（§118）。
123. **tiler 空转在丢掉“有片元 shader、顶点 shader 不写内存”的 draw 后消失（这一轮片元负载也几乎没了，两种解释分不开）；原厂每线程寄存器有 16 到 96 六档，我们只有 32 / 48 / 64**（chain298、chain299、vsnap290 离线；exp214、exp215；dmesg 0，频率、属性、库已还原）。
   - **更正**：`ITER_TILER_JOB_COMPLETED` 按 draw 计，不按 pass。§96、§120 里“每个 tiler job”都是每个 draw。TOTK 每帧约 470 个 draw，平均每个空转约 800 周期，原厂约 110。
   - 已排除：chain298（979.2 MHz，`vulkan_tiles` 每 pass 1 / 9 / 33 个 draw）每个 draw 空转 0–28 周期，和原厂一样，命令流逐 draw 处理不是原因。去掉 VT 的等待（`SKIP_PAIRS=6` / `130`，c243、c257、c275、c276、c278）空转从约 1070 升到约 1400（每千三角形），pass 中途的等待也不是。c286 的 `LINK_VARY` + `VARY_NOFS` 没有改变非 DVS 图元数和空转。
   - chain299（exp215，238.74 MHz、DDR 2750，`skipped` 0）：新开关 `PANVK_G2_SKIP_CLASS` 按类别丢 draw。每帧（除 b 外各一轮）：

     | 丢掉 | draw | 空转 k | 非 DVS 图元 k |
     | --- | --- | --- | --- |
     | 不丢（b1 / b2） | 469 / 481 | 405 / 394 | 4.91 / 4.86 |
     | 没有片元 shader | 408 | 390 | 4.42 |
     | 顶点 shader 写内存 | 423 | 426 | 2.93 |
     | 有片元 shader 且顶点不写内存 | 115 | **6** | 1.84 |
     | 实例化 | 437 | 301 | 3.48 |
     | indirect | 463 | 374 | 4.80 |
     | 顶点 shader 用栈 | 449 | **258** | 3.36 |

     原厂（c289 v1，按约 20 fps 折算）约 57k。丢 draw 会改画面，`GPU_ACTIVE` 的变化不能当价格。两处混淆：倒数第四行（值 4）同时去掉了几乎全部片元负载（截图 41 KB），所以也可能是“空转只在片元占着核时出现”，chain298 没有片元负载时空转为 0 和这个解释相符；用栈那轮的截图少了菜单文字和发光线条，而且我们整个命令缓冲共用一个栈描述符，丢掉用栈的 draw 会让其余 draw 的栈大小也变成 0。
   - **寄存器分配**：原厂 SPD 的 `Register allocation` 除了 3 / 5 / 7（32 / 48 / 64），还有 1、9、11。按二进制里用到的最大寄存器号，分别是 16（r15）、80（r79）、96（r95），即寄存器数 = (值 + 1) × 8，只对 1 / 3 / 5 / 7 / 9 / 11 有依据；计算环里还解出 0、8、10，没有解释。VT 环 460 个 draw：顶点 16 个寄存器 335、32 个 61、48 个 8、64 个 52、96 个 4；片元 16 个 270、32 个 135、48 个 44、64 个 10、80 个 1。我们的 genxml 和寄存器分配器只有 32 / 48 / 64：小 shader 多占一倍寄存器文件，大 shader 溢出到栈。收益还没量。反面证据：LOR 把片元全部声明成 64 个寄存器，`GPU_ACTIVE` 只有 0.98（2.16），那里占用不是瓶颈。TOTK 每帧 `EXEC_CORE_OCCUPANCY_75` 我们 14.4M，原厂 10.0M。
   - 原厂每个 draw 一个栈描述符（88 个能读到的 draw 里约 66 个大小为 0，顶点和片元指向同一个），我们整个命令缓冲共用一个，按其中最大的栈设。
124. **每个 draw 单独的栈描述符没有收益；寄存器占用只是很小的限制，16 个寄存器那一档先不做**（chain300，exp216，`sgtotk/c300`，238.74 MHz、DDR 2750，`skipped` 0，dmesg 0，库、频率、属性已还原）。
   - `PANVK_G2_TSD_PER_DRAW=1`（新，默认 0）：两个 shader 都不用栈的 draw 指向大小为 0 的栈描述符，和原厂一样。合成回归 36/0，截图大小正常（没有逐张看）。`PANVK_G2_VS_REGS_MIN`（新，只测量）：顶点 shader 至少声明这么多寄存器；片元用已有的 `PANVK_G2_FS_REGS_MIN`。

     | 轮 | 每千三角形 `GPU_ACTIVE`（千周期） | 空转 k / 帧 |
     | --- | --- | --- |
     | b 默认 | 27.74 / 27.82 / 27.82 | 388 / 382 / 379 |
     | t `TSD_PER_DRAW=1` | 28.02 / 27.85 / 27.80 | 378 / 384 / 385 |
     | v `VS_REGS_MIN=64` | 27.85 / 27.79 | 406 / 396 |
     | f `FS_REGS_MIN=64` | 28.53 / 28.39（**+2.4%**） | 380 / 381 |

   - f 让 `EXEC_CORE_OCCUPANCY_75` 从 14.6M 升到 49.5–50.8M，开关确实生效。能驻留的片元线程减半只慢 2.4%；改成 16 个寄存器是反方向加倍。没有直接量，推测收益比 2.4% 小。v 没有变化，顶点侧做 16 档没有意义。
   - 80 / 96 个寄存器（大 shader 不溢出）也不优先：每帧 `LS_MEM_READ_FULL` / `WRITE_FULL` 我们 60k / 221k，原厂 66k / 229k，溢出读写量没有比原厂多。没有直接上机定价。
   - 空转在四种配置下都不变，来源仍未找到。现在又排除了栈描述符和寄存器占用。还没解释的相关差别：`DVS_WARPS` 每帧 9.3k 对 15.2k，非 DVS 可见图元 4.8k 对 2.3k。
125. **tiler 空转约一半来自 varying 超过 80 字节的 draw：硬件对它们不做延迟着色。链接时按分量打包能去掉这部分空转，但片元时间变长，整体没有收益，默认不开**（chain301 exp217、chain302 exp218，`sgtotk/c301`、`c302`，TOTK 238.74 MHz、DDR 2750，`skipped` 0，dmesg 0，库、频率、属性已还原）。
   - `DVS_WARPS` 的差别已解释：它来自原厂的 pre-pass。开 HSR 后（c207）我们每千三角形 38.8–39.5，原厂 41.5–41.8，默认 25.5；空转不变。
   - 硬件规则（`vulkan_tiles`，每 pass 33 个 draw，新用例 `fixtures/tiles_vary.*`，979.2 MHz）：每顶点 generic varying 16–80 字节时 98.5% 的图元走 DVS，96–192 字节时约 11%。两个驱动一样。
   - 我们约 13% 的 draw 是 96–160 字节（`dvsstat`）。原厂能读到的 draw 里最大 56 字节，按分量打包。
   - `PANVK_G2_SKIP_VARY=96`（新，只测量，丢掉这些 draw，约 80 个）：空转 389k → 188k / 帧，非 DVS 图元 4.9k → 0.65k。丢 draw 改画面，不能当价格。
   - `PAN_G2_LINK_VARY=2`（新，默认 0）：VS 和 FS 一起编译时先转成 IO intrinsic，再跑 Mesa 公共的 `nir_opt_varyings_bulk`（去掉没用的和常量输出，按分量打包）。回归 36/0，`tiles_vary` 五种大小的像素哈希和默认一样，TOTK 标题画面一致。

     | 每千三角形（三轮） | 默认 | `LINK_VARY=2` | 变化 |
     | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 27778 / 27726 / 27803 | 28028 / 28259 / 28225 | **+1.4%** |
     | `ITER_TILER_ACTIVE` | 4844 / 4821 / 4824 | 4329 / 4293 / 4345 | −10.5% |
     | `ITER_FRAG_ACTIVE` | 16834 / 16828 / 16732 | 17469 / 17521 / 17607 | +4.4% |
     | `LS_MEM_WRITE_SHORT` | 1133 / 1139 / 1135 | 711 / 706 / 714 | −37% |
     | `EXEC_CORE_OCCUPANCY_25` | 25.9k | 34.1k | +31% |

     每帧空转从约 390k 降到约 225k。指令发射数不变（−0.3%），所以片元变慢不是多执行了指令。§119 里“varying 打包不值得做”的结论对，但当时只算了写带宽，没看到 DVS 这一层。
   - 片元变慢的原因见 §126：长的顶点 shader 被推迟到片元阶段执行，不是打包后的片元代码。
126. **varying 打包加上“长顶点 shader 提前着色”，TOTK 每三角形 `GPU_ACTIVE` −2.0%；帧率变化在噪声内**（chain303、chain304，exp219，`sgtotk/c303`、`c304`，238.74 MHz、DDR 2750，`skipped` 0，dmesg 0，库、频率、属性已还原）。
   - `PANVK_G2_EARLY_VS=N`（新）：有片元 shader、顶点 shader 二进制不少于 N 字节的 draw，`VARY_SIZE` 至少报 96，硬件就在 tiler 阶段做它的 varying 着色。多报只多占几何缓冲，不改画面。
   - 分离原因（chain303，两轮，每千三角形，`GPU_ACTIVE` / `ITER_FRAG_ACTIVE` / `ITER_TILER_ACTIVE`）：默认 27741 / 16780 / 4826；只打包 28139 / 17581 / 4289；全部提前、不打包 27877 / 16383 / 5567；打包且全部提前 27668 / 16213 / 5525；打包且 8 KiB 以上提前 27426 / 16153 / 4943；不打包、8 KiB 以上提前 27490 / 16345 / 5040。打包后的片元代码本身不慢，慢的是片元等长顶点 shader。
   - 门槛（chain304，三轮，都带打包，对默认）：

     | N | `GPU_ACTIVE` | `ITER_FRAG_ACTIVE` | `ITER_TILER_ACTIVE` |
     | --- | --- | --- | --- |
     | 2048 | −0.1% | −3.2% | +8.7% |
     | 4096 | −1.7% | −4.2% | +1.9% |
     | **8192** | **−2.0%**（27103 / 27280 / 27174，默认 27808 / 27692 / 27718） | −4.4% | +1.7% |
     | 16384 | −0.1% | +0.6% | −5.0% |

   - 归因：TOTK 的收益几乎都来自 `EARLY_VS`。chain303 里不打包只提前是 27423 / 27557，打包加提前是 27311 / 27541，差别在轮间噪声内。LOR 没有分开测；它的 tiler 迭代器少 18%，提前着色只会让 tiler 变忙，所以推断 LOR 的收益来自打包。
   - fps 平均：默认 18.54，8192 时 18.52，轮间噪声约 ±3%，看不出差别。
   - 这条路没有消掉 tiler 空转：8192 时空转反而多 9%，收益来自片元。
   - `tools/analysis/pertri.py`（新）：按组比较每千三角形的计数器。
   - **`PAN_G2_LINK_VARY=2` 曾让 LOR 启动即崩**（chain305 exp220，4/4 轮，编译管线时 SIGSEGV；同一驱动关掉两个开关 4/4 正常；TOTK 和合成回归都没碰到）。`nir_opt_varyings` 把片元里的 buffer 读取当成可能搬到顶点的表达式，而 Vulkan 的 buffer 指针从 cast 开始，`nir_deref_instr_get_variable` 返回空。`nir_system_value_from_instr` 和 `can_move_deref_between_shaders` 各加了空指针判断（exp221 起）。换编译 pass 时，合成回归和 TOTK 都过还不够，LOR 也要跑。
   - **`PAN_G2_LINK_VARY=2` + `PANVK_G2_EARLY_VS=8192` 设为默认**（chain305 exp221，`sgtotk/c305`）。负载测试 9 个模式 × 4 次、回归 36/0，dmesg 0，LOR 没有新的崩溃记录，画面一致，设置、库、频率已还原。LOR（979.2 MHz、DDR 最高档），三轮开 / 关，三角形数相同（318k / 帧）：

     | 每千三角形 | 关 | 开 | 变化 |
     | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 45409 / 45597 / 45334 | 43454 / 43676 / 43708 | **−4.0%** |
     | `ITER_FRAG_ACTIVE` | 42052 | 40410 | −3.9% |
     | `ITER_TILER_ACTIVE` | 10465 | 8554 | −18.3% |
     | `COMPUTE_ACTIVE` | 94242 | 67008 | −28.9% |

     每帧约 14.44 → 13.87 M，GPU 占用约 90% → 86.5%。fps 两边都是 61.1：这次 `frame_rate=120`、`vsync=0` 仍停在 61，GPU 没有满载，原因没查（§113 同样设置是 69），所以没有帧率结论。没有和原厂同日对照。

127. **exp221 和原厂同日对照：TOTK 锁频下每三角形 `GPU_ACTIVE` 多 8.1%（exp209 时 10.5%），片元迭代器时间已持平，剩下的在 tiler 迭代器和重叠**（chain306，238.74 MHz、DDR 2750，各 4 轮 ABBA，`skipped` 0，dmesg 0，`sgtotk/c306`）。
   - fps：我们 19.51 / 18.36 / 18.53 / 18.89（18.82），原厂 20.86 / 20.80 / 20.71 / 20.33（20.68），慢 9.0%。
   - 每千三角形（`gapsplit.py`）：

     | 项 | 我们 | 原厂 | 差 |
     | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 27332 | 25285 | +2047 |
     | 片元迭代器 | 16182 | 16162 | +20 |
     | tiler 迭代器 | 4960 | 3508 | +1452（其中空转 +1072） |
     | compute 迭代器 | 2866 | 3731 | −864 |
     | 迭代器重叠 | −1671 | −2731 | +1060 |
     | 没有迭代器在跑 | 4995 | 4616 | +379 |

   - 发射槽仍多 22%，但没有变成片元时间。

128. **系统调频下 TOTK 和原厂持平（23.14 对 23.09 fps）；同一份 SPIR-V，我们长顶点 shader 的 varying 段比原厂整份主程序还长，差出来的部分约七成是没有提走的 uniform 计算和 UBO 读；§121 的估价漏了这一段**（chain307 exp221，`sgtotk/c307`；`vulkan_vscompile`，107 个 TOTK 顶点模块，数据在 `tools/work/vscomp`）。
   - chain307（GPU、DDR 都不锁，各 4 轮 ABBA，`skipped` 0，dmesg 0，已还原）：我们 23.04 / 23.02 / 23.25 / 23.25，原厂 23.14 / 22.85 / 23.36 / 22.99。每轮结束时的单次采样 `gpu_mhz`：我们 387 / 404 / 421 / 375，原厂 377 / 335 / 363 / 295，平均高约 16%，即同样帧率更费电。
   - `vulkan_vscompile`（新）：同一份顶点 SPIR-V 配一个读全部 varying 的片元 shader，在两个驱动上只编译、不提交，取 pipeline cache 里的机器码。107 个模块两边都编过。`vscompare.py` 汇总。片元是自动生成的，顶点格式都按 32 位分量给，所以和游戏里的变体不完全一样。
   - 原厂的每个管线有三段：顶点主程序、pilot、片元。**位置和 varying 共用一份主程序**，最后按 `u232` 掩码选写哪些输出；我们是两份，位置段和 varying 段各算一遍。
   - 例子（静态条数）：

     | 模块 | 我们 位置 / varying | 其中只依赖 uniform | 其中 UBO 读 | 原厂 主程序 / pilot | 原厂主程序里的读 |
     | --- | --- | --- | --- | --- | --- |
     | `5b093403` | 629 / 1080 | 67 / 250 | 22 / 40 | 685 / 472 | 0 |
     | `8d2af002` | 422 / 925 | 53 / 233 | 17 / 43 | 587 / 481 | 0 |
     | `52ab6543` | 509 / 776 | 108 / 204 | 22 / 28 | 520 / 420 | 0 |

     位置段不比原厂差，varying 段比原厂整份主程序还长。1250–1700 条这一类（9 个相近的模块）都是这个样子。
   - 更正 §121：“pilot 在顶点侧 < 1%”只定价了位置段和最长的两个 shader。这一类 shader 的 varying 段正好是 `EARLY_VS` 门槛（8–16 KiB）里的那些：它们慢，推迟到片元阶段会让片元等，提前做又占 tiler（§126）。把它们缩短到能推迟的上限是 tiler 迭代器少约 650 / 千三角形（约 2.4%，chain303 只打包的轮次），前提是片元不再等。
   - 10 个相近模块平均：varying 段 932 条，其中只依赖 uniform 217 条，给 UBO 读装偏移的 `MOV_IMM` 约 30 条；原厂整份主程序 583 条。两项合计约占差距（349 条）的七成，占 varying 段的 27%。剩下约 100 条主要是其余 `MOV_IMM`（0、1.0）、`FADD` 和 sin/cos 展开（我们 21 条，原厂 13 条 `FSINCOS`）。
   - 按 chain303，推迟 ≥ 8 KiB 的 shader 让 tiler 少 654、片元多 1428（每千三角形），片元那部分要少 54% 以上才划算。等待是跟 UBO 读还是跟运算条数走，还没量。
129. **LOR 每三角形 `GPU_ACTIVE` 比同日的原厂少 2.9%**（chain308 exp221，`sgtotk/c308`，979.2 MHz、DDR 最高档、`frame_rate=120`、`vsync=0`，各 3 轮 ABBA，dmesg 0，设置和库已还原）。

     | 每千三角形（三轮） | 原厂 | 我们 | 变化 |
     | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 44946 / 44880 / 44999 | 43677 / 43703 / 43578 | **−2.9%** |
     | `ITER_FRAG_ACTIVE` | 40889 / 40697 / 40953 | 40504 / 40493 / 40373 | −1.0% |
     | `ITER_TILER_ACTIVE` | 4971 / 4975 / 4981 | 8549 / 8594 / 8520 | +72% |
     | `COMPUTE_ACTIVE` | 36214 / 35978 / 36063 | 66758 / 66744 / 66924 | +85% |

   - 帧率两边都在 60.9–61.1，GPU 没有跑满，所以只能比周期。第一轮（预热）我们是 71.76 fps、GPU 满载，之后所有轮次都停在 61，原因不明。
   - TOTK 用 exp221 重新采了顶点权重（`PANVK_G2_VS_PROFILE=5`，`c308/prof`，`map.txt` 是模块和二进制的对应）。按顶点数加权，只依赖 uniform 的指令在位置段占 16.5%，在 varying 段占 25.0%。
   - 顶点数最多的两个长 shader（每帧各约 2.2 万顶点）在游戏里的 varying 段是 777 / 656 条，`vscompile` 里只有 89 条，因为游戏里的 varying 要乘 `gl_Position.w`（`pan_nir_lower_noperspective_vs`），位置在 varying 段里又算一遍。`a091dcb3` 的管线没有片元 shader，测试位是运行时读的，varying 段用不到；`228aa496` 的片元 shader 真的用了 noperspective。位置段已经把 1/w 写进顶点包，读回来可以省掉这份重算，约占顶点指令的 5%，没有做。
130. **顶点 pilot 不做：整帧上限约 2.4%，而长顶点 shader 推迟后的代价主要是指令缓存，不是 UBO 读**（chain309 exp221，`sgtotk/c309`，`vcost.py`、`pilotprice.py`；chain303 的计数器重新排序）。
   - 合成测试 `fixtures/tiles_vcost.vert`（13824 个顶点、64 字节 varying、979.2 MHz，`l` 推迟、`e` 提前、`v` 原厂），每遍 `GPU_ACTIVE`：

     | varying 段多做的事 | l | e | v |
     | --- | --- | --- | --- |
     | 无 | 15419 | 85402 | 38390 |
     | 1024 / 2048 个标量乘加 | 61289 / 112867 | 81384 / 86092 | 101216 / 213093 |
     | 64 次 vec4 读，顶点才知道偏移 | 47914 | 81688 | 112973 |
     | 64 次 vec4 读，固定偏移 | 39123 | 82372 | 41602 |

     推迟时每个乘加约 0.003 周期 / 顶点，一次固定偏移读约 0.024。提前着色的代价是固定的（每顶点多约 5 周期），和长度无关。原厂 16 / 32 / 64 次固定偏移读一样快，确认被提到了每个 draw 一次；但它的底数和每条运算的价都比我们高，64 次读时两边才打平，所以同一份源码上 pilot 给它的是追平，不是领先。平板界面的合成器一直占着一部分 GPU，绝对值偏高，只看相对。
   - 按 c308 的顶点数，只依赖 uniform 的运算和读合计 2.4%（varying 段 1.1%、位置段 1.3%）。位置段的价没有单独量过，提前着色的 draw 上又省不到，实际更少。
   - 这些单价套不到游戏里：按它算 8 KiB 以上的 shader 应该推迟，chain303 实测是提前更快，推迟时片元多 1427 / 千三角形，约是单价估计的 4 倍。推迟减提前，变化最明显的计数器是 `EXEC_CORE_OCCUPANCY_25` +45%、`BEATS_RD_OTHER` +29%、`EXEC_STARVE_ICACHE` +11%；`BEATS_RD_LSC` −3%。所以代价跟代码长度和指令缓存有关，pilot 最多把这一类的 varying 段缩短 27%。
   - 另一条路：noperspective 的 varying 要乘 W，varying 段因此重算位置（§129 的 `228aa496`，656 条，去掉后约 90 条）。`PAN_G2_LINK_VARY` 位 4（exp222、exp223，默认关）让 varying 段从顶点包读回位置段写的 1/W。新用例 `fixtures/tiles_nopersp.*`（每个顶点、每遍的 W 都不同，像素对不上就反色）：推迟着色时全对，64 遍、去掉屏障也对；**提前着色时每个像素都错**。exp223 假设提前时一次调用先后跑两段，改成有位置位就用寄存器里的值，仍然全错；没有反汇编确认这处改动真的生效，所以原因未定。提前着色的路径没修好之前，这个位不能进默认。位 3（不乘 W，画面错）只用来量上限。
   - **上限 −0.2%，在噪声内，关闭**（chain310 `ceil`，exp223，`sgtotk/c310`，238.74 MHz、DDR 2750，各 3 轮，`skipped` 0，dmesg 0，已还原）。每千三角形 `GPU_ACTIVE`：默认 27351 / 27343 / 27059，不乘 W 27153 / 27064 / 27353。开关生效了：`228aa496` 变短后自动改成推迟，非 DVS 图元 14.3 → 9.2，指令发射 −0.8%，`EXEC_STARVE_ICACHE` 反而 +1.4%。位 3、位 4 的代码已从驱动撤掉（在 `dbcab8c` 里），用例和 chain310 保留；驱动源码回到 exp221。

131. **TOTK 和原厂的周期差距不随频率变大：238.74 MHz 多 8.9%，412.8 MHz 多 7.5%。多出来的是工作量，不是内存等待**（chain311 exp221，`sgtotk/c311`，DDR 2750，同日两档频率各 3 轮，`skipped` 0，dmesg 0，库、频率、属性已还原）。
   - 起因：锁 238.74 MHz 多 8.1%（§127），系统调频多 13.1%（§128）。后者两边的频率不同（每轮单次采样平均约 397 对 342 MHz），分不清是内存等待还是频率不同。
   - fps：238.74 MHz 我们 19.13 / 17.90 / 18.84（18.62），原厂 20.49 / 20.47 / 20.51（20.49），慢 9.1%，和 chain306 一致。412.8 MHz 我们 25.68 / 25.56 / 25.43（25.56），原厂 24.45 / 25.35 / 25.23（25.01），没有落后。
   - 每千三角形：

     | 项 | 238.74 我们 / 原厂 | 差 | 412.8 我们 / 原厂 | 差 |
     | --- | --- | --- | --- | --- |
     | `GPU_ACTIVE` | 27465 / 25220 | +2245 | 33218 / 30892 | +2325 |
     | 片元迭代器 | 16110 / 16147 | −37 | 18462 / 17793 | +669 |
     | tiler 迭代器 | 4955 / 3513 | +1442 | 5886 / 4055 | +1830 |
     | compute 迭代器 | 2856 / 3713 | −857 | 3127 / 4158 | −1031 |
     | 迭代器重叠 | −1669 / −2726 | +1057 | −2070 / −3095 | +1026 |
     | 没有迭代器在跑 | 5213 / 4572 | +640 | 7812 / 7981 | −169 |

   - 频率升到 1.73 倍，每三角形周期我们涨 21%，原厂涨 22.5%。系统调频下的 13.1% 有一部分是我们频率更高带来的，不能当成同频差距。
   - 412.8 MHz 时片元多出的 669 伴随片元线程 +7.2%（238.74 时 +2.7%），两边采到的画面不完全一样，不单独下结论。
   - 最大的一项仍是 tiler 迭代器。位置着色的 warp 数、图元数两边相同，`TILER_ACTIVE` 只多 11%–17%，其余是空转。相关的做法都已量过：推迟长顶点 shader（§126）、缩短 varying 段（§130）、与片元重叠（§98–§102）。

132. **重开 VT 与片元重叠：§87 和 §102 各留了一条间接等待，合起来测仍只有 −1.7%；剩下的等待多半不是真依赖**（chain312 exp221，`sgtotk/c312`，238.74 MHz、DDR 2750，各 3 轮，`skipped` 0，dmesg 0，已还原）。
   - 每千三角形 `GPU_ACTIVE`：默认 27165 / 27226 / 27322；`SKIP_CLEAN_SITES=29` 26987 / 26864 / 26825（−1.3%）；再加 `SKIP_PAIRS=4` 26733 / 26683 / 26866（−1.7%）；`SKIP_PAIRS=6` 24811 / 24680 / 24693（−9.2%）。
   - 诊断轮（每秒）：取消约 600 次，VT 仍发出约 740 次等片元：draw 454、命令缓冲结束 204、pass 开始 57、signal 29。
   - 离线看 247 个 TOTK 模块的 SPIR-V：存储缓冲只有 binding 17、21、22，没有 shader 写图像。107 个顶点模块里 84 个不碰存储缓冲。写的 23 个里 22 个只写 binding 22，那是缺页记录：原子加拿到序号，小于 64 才把地址写进去；17、21 在这些模块里只读。写 17 / 21 的是 1 个顶点、14 个片元和 17 个计算模块。
   - 现在的规则比真实依赖粗：前面有片元写过存储，后面任何 draw 都等；顶点 shader 写任何存储也等，缺页记录也算。`PANVK_G2_SKIP_CLEAN_SITES` 加了位 16、17（exp224，只测量，不安全）量按缓冲判断的上限。
   - chain313（exp224，`sgtotk/c313`，各 3 轮，都带 `SKIP_PAIRS=4`，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 27258 / 27675 / 27381；位 16（顶点和前面的片元都碰存储缓冲才等）27354 / 26739 / 26610（−2.0%）；再加位 17 27078 / 26469 / 26445（−2.8%）；`SKIP_PAIRS=6` 25110 / 24969 / 24667（−9.2%）。
   - 位 16 加位 17 时每秒仍在 draw 处等约 350 次：顶点读存储缓冲且前面的片元写过 199，顶点写且片元写过 87，顶点读贴图 64。
   - chain314（exp225，临时在描述符写入处记日志，补丁没提交，一轮）：binding 17 / 21 / 22 都是从两块 64 MB 缓冲里切的小片（17、22 每片 4 KB，21 从约 190 KB 到 1.5 MB），同一块缓冲里还有 uniform 缓冲。日志只按缓冲合计，没有比较同一时间窗里顶点和片元的切片是否重叠。
   - 所以“前面的片元写过存储”仍可能包含很多假依赖。`SKIP_CLEAN_SITES` 加位 18（exp226，只测量）：缓冲从不让 draw 等，量按地址范围判断的上限。
   - chain315（exp226，`sgtotk/c315`，各 3 轮，都带 `SKIP_PAIRS=4`，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 27113 / 27724 / 27518；位 16、18 26788 / 26565 / 26816（−2.7%）；再加位 17 26930 / 26281 / 26611（−3.1%）；`SKIP_PAIRS=6` 25296 / 24747 / 24978（−8.9%）。
   - **更正：上面 chain312、313、315 里带 `SKIP_PAIRS=4` 的上限都偏低。** 诊断轮里 VT 仍每秒等计算队列约 390 次（`vtc=first306 / begin70 / other12`）。`g2_quiet_need()` 在片元队列空闲时给 VT 补上片元以前等过的计算队列的点，绕过了 `SKIP_PAIRS`；计算队列自己在等片元，所以间接等待一直在。§102 的 f、g 两轮也带 `SKIP_PAIRS=4`，诊断里同样有 `vtc=first` 约 370，它关闭这条线的理由要重新看。`SKIP_PAIRS=6` 不受影响（VT 发出的等待是 0）。exp227 让 `SKIP_PAIRS` 也管住补上的点（默认 0，默认路径不变），chain316 重测。
   - chain316（exp227，`sgtotk/c316`，各 3 轮，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 27182 / 27204 / 27268；只有 `SKIP_PAIRS=4` 27067 / 26912 / 27320（−0.4%）；再加位 16 26371 / 26236 / 26180（−3.5%）；位 16、18 26131 / 25738 / **30207**；位 16–18 25880 / 26252 / 26113（−4.2%）。位 16、18 第三轮片元时间也多约 18%，是离群轮，原因没查，前两轮平均 −4.7%。传递来的等待已经没有（`vtc` 全 0），所以上面那个漏洞只解释了约 1 个百分点，离 `SKIP_PAIRS=6` 的约 −9% 还差一半。
   - chain317（exp228，临时在描述符写入处记贴图，补丁没提交，一轮，位 16–18 加 `SKIP_PAIRS=4`）：剩下的等待都来自顶点 shader 读贴图（约 60 次/s）。5999 条记录里绝大多数是 4×4 或约 330×200 的贴图，上次当附件是几万个 pass 以前；只有 1600×896 那些（约 100 条）是前 0–2 个 pass 刚画的，真的要等。日志上限 6000 条，含载入阶段。
   - **还有一处漏洞：令牌。** 屏障总是给 VT 发片元令牌（`BARRIER_SB`），等待丢掉后令牌还在攒，满 3 个时强制等一次，命令缓冲结束时再清一次。chain313 诊断里强制等待 476–489 次/s，命令缓冲结束 124–354 次/s，和丢掉约 1222 次/s、每 3 次强制一次的推算相符；是不是剩余差距的原因由 chain318 验证。exp229 加 `SKIP_CLEAN_SITES` 位 19（片元令牌改为真要等时才发，单独开是安全的）和位 20（顶点读贴图从不等，只量上限），默认 0。
   - chain318（exp229，`sgtotk/c318`，各 3 轮，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 27117 / 27261 / 27123；只开位 19 27487 / 27442 / 27367（+1.0%，单独开没有好处）；`SKIP_PAIRS=4` 加位 16–19 24904 / 24764 / 24850（**−8.6%**）；再加位 20 24550 / 24561 / 24328（−9.9%）；`SKIP_PAIRS=6` 24652 / 24520 / 24396（−9.7%）。同序 fps 均值：18.39、18.64、21.19、21.85、21.95。和 chain316 同样去掉位 19 的 −4.2% 相比，令牌强制的等待就是剩下那一半差距。诊断轮里命令缓冲结束的清令牌从 124–354 次/s 变成 0。
   - 所以按地址跟踪缓冲的上限是 −8.6%，超过事先定的 5%，**这条线重开**；正式版的做法等 chain319、chain320 定。§87、§98–§102 关闭它时量的上限都带着令牌这处漏洞。但 −8.6% 里有几条是直接丢的，正式版不一定都能拿到：等计算队列、signal 处、命令缓冲结束处、缓冲从不冲突。chain319（exp230，加位 21 = 位 17 只管 signal 的那一半）逐条加回来量各值多少。
   - chain318 的 60 s 截图：n1、s1 是标题菜单加全黑背景，s2 背景很暗，其余轮正常；是切场景的暗场还是去掉等待画坏了，没有核实。位 19 现在对所有等片元的队列都生效（源是片元就跳过），COMPUTE←FRAG 也改成按需发（`ondemand` 825 → 3023 次/s），单独开 +1.0% 可能来自这里，正式版只该管 VT。
   - chain320（exp230）补一个对照：§87 的规则加位 19，计算队列的等待照留。§87 的约 2% 也是带着令牌漏洞量的。
   - chain319（exp230，`sgtotk/c319`，各 3 轮，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`（括号里是 fps 均值）：

     | 组 | 三轮 | 变化 |
     | --- | --- | --- |
     | b 默认 | 27227 / 27317 / 27210 | （18.52） |
     | m（chain318 的 m） | 25435 / 25352 / 24874 | −7.5%（21.23） |
     | p：m，计算队列的等待照留 | 26096 / 26100 / 26262 | −4.0%（20.05） |
     | q：m，signal 和命令缓冲结束照等 | 26452 / 26509 / 26265 | −3.1%（19.87） |
     | r：m，只有命令缓冲结束照等 | 25746 / 25853 / 25859 | −5.3%（20.44） |
     | t：m，缓冲按 shader 实际使用判断 | 26188 / 25934 / 26127 | −4.3%（19.79） |

   - m 今天是 −7.5%，chain318 是 −8.6%；m 前两轮的片元时间多约 4%，画面可能不完全一样。
   - 逐条加回，每条都损失 2–4 个百分点，而且不能相加：留下任何一类，VT 都会重新排到片元后面。所以正式版要同时处理计算队列、signal 和缓冲冲突，单做一条只有 −3% 到 −5%。命令缓冲每帧约 13 个，边界处的等待也值约 2 个百分点。
   - 打算做的正式版（`PANVK_G2_VT_TRACK`，先默认关）：按命令缓冲记片元和计算队列写过、读过的地址范围，draw 处和 VT 要读写的范围（顶点、索引、间接、uniform、存储缓冲，加上命令流替片元拷的 uniform）比较，重叠才等。凡是说不清的一律当作全部重叠：BDA、描述符数组、update-after-bind、没有登记过的计算队列工作、二级命令缓冲、上一个命令缓冲留下的工作。signal 处只有等待者自己已经覆盖同一个同步点时才不补等。顶点读贴图和条件渲染照旧要等。
   - 第一步（exp231，`PANVK_G2_VT_TRACK=1`）只计数：编译时从 SPIR-V 记下每个 shader 通过描述符读写哪些缓冲，录制时从主机内存里的描述符取地址范围，draw 处判断会不会重叠、为什么。录制内容不变。chain321 在 TOTK 上量真冲突有多少，再决定要不要写真正减少等待的第二步。图像附件的地址还没登记，第二步之前要补。
   - chain320（exp230，`sgtotk/c320`，各 3 轮，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 27210 / 27322 / 27503；u（§87 的规则加位 19，524317）26864 / 27192 / 26963（−1.2%）；v（u 加 `SKIP_PAIRS=4`）26457 / 26611 / 26553（−2.9%）；w（u 去掉 signal 和命令缓冲结束处，524300）27213 / **31876** / 27257。w 第二轮片元时间也多约 19%，和 chain316 的离群轮同一种样子，两次出现在不同设置里，原因没查；另两轮和默认持平。fps 均值 b 18.75、u 18.53、v 19.00，差别在轮间波动内。
   - 所以去掉令牌漏洞后，“片元没碰全局内存就不等”仍只值约 1%，不能代替按地址判断。
   - chain321（TOTK，一轮计数，dmesg 0，已还原）：exp231 没打印出数字，因为那行的前缀不在日志白名单里；exp232 改成 `recstat vttrack` 后重跑。每秒要等的次数（t=313909 那一行，其余各行相近）：等片元 `tex` 60、`unknown` 192、`fsr` 79、`end` 324；等计算 `tex` 60、`unknown` 238、`fsr` 71、`end` 320。顶点、索引、间接参数、顶点着色器读写这几项全是 0。同期默认录制每秒发约 1350–1930 次顶点等待（`recstat` 的 `emit`）。`unknown` 和 `end` 都和命令缓冲个数同一量级：前者主要是每个命令缓冲开头不知道更早的工作写了什么，后者是结尾统一等。
   - 第二步（exp234，`PANVK_G2_VT_TRACK=2`，默认关）真正减少等待。比第一步多处理：渲染目标的内存算作片元写入；片元 uniform 只看命令流真的会拷的那几段；屏障里等顶点队列的一方若自己也等了另外两个队列，顶点发信号时就不用先补上留着的等待；创建过 sparse 缓冲后一律当作冲突（同一块内存可能有两个地址）。没处理的一种情况：顶点着色器写的缓冲和某张图像共用内存，而那张图像之前只被采样过。
   - chain322（exp234，`sgtotk/c322`，各 3 轮，`skipped` 0，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 27200 / 27349 / 27285；g（`VT_TRACK=2`）26754 / 26905 / 26183（**−2.4%**）；m（chain318/319 的上限）24903 / 24874 / 25275（−8.3%）。fps：默认 18.64 / 17.93 / 18.75（18.44），g 20.40 / 19.81 / 19.91（**20.04，+8.7%**），m 21.32 / 21.21 / 21.41（21.31）。诊断轮里剩下的等待：等片元 `unknown` 197、`end` 357、`tex` 122（其中一半是渲染目标那一组重复计数），`fsr` 0。要再往上限靠，得处理命令缓冲的开头和结尾。
   - 截图 m3 很小（2.58 MB），看过是标题背景的暗场，石壁纹理和标题正常。chain318 的 n1、s1、s2 没有逐张重看，不能据此下结论。
   - `tools/vulkan_vtdep`（`vtdep-build.sh`，在 Ubuntu-26.04 里编译）：计算、片元、拷贝写缓冲，后面的 draw 当顶点缓冲、索引、间接参数、VS UBO、VS SSBO、FS UBO 读，另有先读后写（war）和三个队列轮流加一（chain）；命令缓冲切在写和读之间。单进程各 4 帧：默认和 `VT_TRACK=2` 都 0 错；`SKIP_PAIRS=6` 在除 chain 外的 19 个用例里全错，所以测试抓得到问题，只有 chain 这一项没有鉴别力。原厂驱动不支持顶点着色器写缓冲，跑不了。chain323 在 8 进程负载下重跑，并测 LOR。
   - chain323（exp234）负载部分：`vulkan_vtdep` 默认 0/4、`VT_TRACK=2` 0/12 失败，`SKIP_PAIRS=6` 如预期失败；`vulkan_unatt` 模式 0–8 各 0/4；dmesg 0。LOR 部分没跑完就停了（已还原），因为代码复核找出问题，要换 exp235。
   - 代码复核（只读代码）找出的问题，exp235 全部修掉：（1）**计算→顶点→片元的传递依赖会丢**：片元队列只靠每个 pass 的 tiling 跟在顶点队列后面，顶点不再等计算后就没人等了；改成屏障让顶点等计算时片元也等。（2）条件渲染下的 `vkCmdClearAttachments` 不走普通 draw 路径，会过早读条件；（3）同一路径的片元读没记录；（4）条件 dispatch 读的条件没记录；（5）外部内存可能让同一块内存有两个地址，按 sparse 一样处理；（6）图像范围漏了平面内偏移。另有一条没有定论：屏障在留着的等待之前就失效了只读缓存，中间的 draw 可能又把旧数据读进来；exp235 在等待发出后再失效一次。
   - `vulkan_vtdep` 加了 via 用例，专测第（1）条。chain324 用 exp235 重跑全部验证。
   - chain324（exp235，`sgtotk/c324`，dmesg 0，已还原）：`vulkan_vtdep` 单进程 `VT_TRACK=0 / 2` 都 0 错（exp234 的 via 错 158/192）；8 进程负载下默认 0/4、`VT_TRACK=2` 0/12 失败，`SKIP_PAIRS=6` 如预期失败；`vulkan_unatt` 模式 0–8 各 0/4；回归 36 过 0 败。
   - chain324 的 LOR（979.2 MHz，各 3 轮）：默认 61.15 / 61.05 / 61.04 fps，`VT_TRACK=2` 61.04 / 61.15 / 61.05，没有变化。TOTK（238.74 MHz，各 3 轮）：默认 18.51 / 18.30 / 18.64（18.48），`VT_TRACK=2` 19.97 / 19.82 / 19.87（**19.89，+7.6%**）；每千三角形 `GPU_ACTIVE` 27354 / 27220 / 27190 对 26420 / 26090 / 25931（**−4.1%**）。修掉漏洞没有损失收益。两个游戏的截图正常。
   - exp236 起 `PANVK_G2_VT_TRACK` 默认 2。复核里的第（2）到（6）条没有专门的用例，只靠代码复核；顶点着色器写的缓冲和只被采样过的图像共用内存这一种情况仍没处理。
   - chain325（exp236 默认配置对原厂，同日，`sgtotk/c325`，各 3 轮，`skipped` 0，dmesg 0，已还原；`vulkan_vtdep` 0 错，回归 36 过 0 败）。fps：238.74 MHz 19.99 / 19.80 / 20.07（19.95）对 20.76 / 20.96 / 21.03（20.92，我们 −4.6%）；412.8 MHz 25.40 / 25.36 / 25.60（25.45）对 25.67 / 25.43 / 25.18（25.43）；系统调频 23.50 / 23.91 / 23.17（23.53）对 23.04 / 23.44 / 22.75（23.08）。每千三角形 `GPU_ACTIVE`：238.74 MHz 26479 对 25341（**+4.5%**，exp221 在 chain311 是 +8.9%）；412.8 MHz 32270 对 31170（**+3.5%**，原来 +7.5%）。系统调频下两边频率不同，每三角形周期不能比。
   - 剩下的等待怎么去掉（设计，还没写）：每个命令缓冲记下头部（顶点队列第一次真正等待之前）碰过的内存，和尾部（最后一次等待之后）片元、计算队列写过的内存；提交时 CPU 把队列上累积的尾部和新命令缓冲的头部比较，重叠才在两者之间插一段录好的完整屏障。结尾不再统一等，开头不再当作“未知”。要顾及：顶点发信号时依赖前一个命令缓冲里还没兑现的等待；第一次等待要补上前一个命令缓冲留下的缓存失效；二级命令缓冲和贴图读取仍按全部冲突处理。先用 chain326 定价。
   - chain326（exp237，TOTK 238.74 MHz，各 3 轮，dmesg 0，已还原），每千三角形 `GPU_ACTIVE`：默认 26472，去掉开头的未知（6）26379（−0.4%），去掉结尾的等待（10）26401（−0.3%），两样都去（14）26298（−0.7%）。**偏低，不能用来下结论**：每个命令缓冲第一次用计算队列时，起始位置没登记，又被标成“未知”（chain322 诊断里的 `cunk=…/361`，和命令缓冲个数同量级），开头等计算队列的那部分没有去掉。exp238 在命令缓冲开始时登记位置，chain327 重测并数剩下的等待。
   - chain327（exp238，命令缓冲开始时登记计算队列位置，其余同 chain326，`sgtotk/c327`，dmesg 0，已还原）：去掉结尾等待 −0.4%，开头结尾都去 −0.6%。诊断里计算侧“未知”仍有 49/376，开头那部分没有完全去掉，所以这是偏低的估计；但即使全部去掉，上限也只有约 4 个百分点（chain322 的 m 对 g）。提交时比较头尾范围的做法先搁置。

133. **TOTK 在实际玩的条件下不受 GPU 限制：标题场景是应用自己锁 30 fps，进游戏后是应用的一个 CPU 线程占满，两个驱动一样慢**（chain328–331，exp236 对原厂，2026-12-19，dmesg 0，已还原）。目标改为用户定的“原厂 150%–200%”。
   - 标题场景：应用打印 `cutscene: presents held at 30 fps`。解锁用 `LARECOMP_UNLOCKED_FPS=120`、`LARECOMP_CUTSCENE_FPS30=0`。
   - chain328（标题，解锁，`sgtotk/c328`）：979.2 MHz、DDR 9600，我们 45.43 / 45.41 fps，原厂 42.75 / 42.12（我们 +7%），每千三角形 `GPU_ACTIVE` +0.7%，GPU 只忙约 44%。系统调频解锁后我们 23.56 / 23.34，原厂 23.09 / 22.52，和不解锁一样：系统把 GPU 放在 300–400 MHz、L3 417.8 MHz，`user_freq` 一直是 0（SchedGenius 没接管）。
   - chain329（exp236，系统调频，`sgtotk/c329`）：`PANVK_KBASE_FRAME_FENCE_DONE=1` 没有作用，解锁 23.8 / 23.3 对 23.0 / 22.6，不解锁 23.0 / 22.8 对 23.0 / 23.2，`user_freq` 仍是 0。
   - 游戏内用 `tools/device/totkworld.sh` 测：直接读平板上的测试存档，约 33 秒进到山洞场景，站着不动采样。chain330（exp236，系统调频）只看了一轮：约 1370 draw/帧，每帧应用用 CPU 搬约 65 MB，GPU 只忙约 41%。
   - chain331（exp236，`sgtotk/c331`，世界里站着不动）：系统调频下我们 6.18 / 6.08 fps，原厂 6.31；GPU 979.2 MHz 加 DDR 9600 下我们 14.29，原厂 15.73。原厂的“导入”轮（j1 6.83）其实仍是拷贝模式，应用日志是 `guest heap import failed (2144 MB)`。
   - chain332（exp236，系统调频，`sgtotk/c332`）：`LARECOMP_UCLAMP_MIN=1024` 没用（6.37 对 6.33）；`LARECOMP_RENDER_BIG=1` 没生效，应用每秒会重设一次亲和性，要同时设 `LARECOMP_FOLLOW_CLOCK=0`。
   - 线程采样（`tools/device/worldprof.sh`，`c332/p1`）：渲染线程约 86% 忙，72% 的时间在 `libmain.so` 的一个三方合并循环（GPU 写过的内存每次 8 字节和快照比较，再写回客体内存），16% 在 `memmove`，我们的驱动只占 3.6%；IPC 0.5，绝大多数是等内存的停顿。也就是说约 85% 的时间在搬数据，原因是游戏的客体堆要在 CPU 和 GPU 之间来回拷贝。
   - 去掉拷贝要让 GPU 直接用客体堆：`VK_EXT_external_memory_host`。原厂 r56p0 虽然列出这个扩展，但主机指针能用的内存类型（0x2）和缓冲能用的（0x4100）没有交集，所以应用的导入在原厂驱动上必定失败；内核本身接受 2144 MB 的导入（用 `libtrace_ioctl.so` 抓原厂的 ioctl 得到参数）。
   - exp239 在 kbase 上实现这个扩展（用户内存导入加 sticky 映射），由 `PANVK_G2_HOST_IMPORT` 控制。`vulkan_hostimport` 16、512、2144 MB 全部 0 错；2144 MB 第一次导入约 1.2 s，再次约 0.5 s。
   - chain333（exp239，系统调频，`sgtotk/c333`，dmesg 0，已还原）：

     | 组 | fps 均值 | GPU 平均频率 | 渲染线程 | 每帧上传 |
     | --- | --- | --- | --- | --- |
     | b1 拷贝（默认） | 8.79 | 282 MHz | 80% | 约 65 MB |
     | r1 拷贝，线程绑快核 | 10.32 | 307 MHz | 79% | 约 65 MB |
     | v1 原厂 | 7.32 | 276 MHz | 86% | 约 70 MB |
     | m1 导入 | **60.00**（最低 60.00） | 966 MHz | 55% | 约 1.2 MB |
     | n1 导入，线程绑快核 | 60.00 | 966 MHz | 52% | 约 1.2 MB |

   - 60 fps 是游戏设置里的上限（`frame_rate = 60`），真实上限更高。收益来自应用不再用 CPU 搬数据，不是 GPU 变快。
   - **画面核对**（chain334，exp239，`sgtotk/c334`，dmesg 0，已还原）。导入的截图比拷贝亮约 45%（平均 R/G/B 约 33/31/23 对 22/22/17），差别不随时间变：导入 45 到 135 s 都是 32–33，拷贝跑到第 5600 帧仍是 22.3（我们）和 22.0（原厂，第 5665 帧）。HUD 亮度相同（99.5 分位都是 134–137）。两个驱动的拷贝模式彼此一致，都少了环境光：人物几乎是黑的，剑柄看不清；导入模式下人物光照完整。应用作者也写过拷贝模式会让着色器读到旧数据或 0，光照变暗。所以差别来自应用的拷贝模式，不是我们画错。`LARECOMP_HOST_IMPORT_NO_WT=1`（k1）画面相同，60 fps，但每帧上传约 18 MB，没有好处。
   - 同一条链，979.2 MHz、DDR 9600，长时间站着不动：拷贝模式我们 15.79 fps，原厂 16.19（取 t=60–312 s，链脚本打印的 13.80 / 13.10 把锁频到期后的尾巴也算进去了）。
   - 走动（w1，导入，系统调频）：走进下一段山洞、触发自动存档、一段过场动画、攀爬，画面正常；过场动画外 55–60 fps，过场由应用锁 30 fps。走动会让游戏多写一个存档槽 `slot_01`，已挪到平板的 `totk-save-w1`，原来的 `slot_00` 没变；以后带 `MOVE` 的测试用 `LARECOMP_SAVE_DIR=save-bench,LARECOMP_SAVE_SEED=save`。
   - exp240：没设 `PANVK_G2_HOST_IMPORT` 时，按进程名给 TOTKDroid 打开导入（KNOBS.md）。应用 0.5.8-beta 的代码路径看过，同样适用，但只在装着的 0.5.3-beta 上跑过。
   - **chain335**（exp240，`sgtotk/c335`，系统调频，站着不动，什么开关都没设，导入由驱动自动打开）：`vulkan_vtdep` 0 错，回归 36 过 0 败（导入关、开各一遍），`vulkan_hostimport` 16 MB 和 2144 MB 都过。和原厂交替三轮：

     | 轮 | exp240 | 原厂 |
     | --- | --- | --- |
     | 1 | 60.00（最低 60.00） | 7.52（最低 4.40） |
     | 2 | 60.00（最低 60.00） | 7.42（最低 4.40） |
     | 3 | 60.00（最低 60.00） | 6.99（最低 2.90） |

     均值 60.00 对 7.31，约 8.2 倍，我们卡在应用的 60 fps 上限。`PANVK_G2_HOST_IMPORT=0`（c1）回到 7.23 fps。`VT_TRACK=0`（t1）同样 60.00 fps，画面差别（0.6–2.0 灰阶）和同设置轮次之间（1.0–2.3）一样大，所以画面不依赖按地址跟踪。脚本里一个变量重名让原厂三轮都叫 `v`，文件只剩最后一轮，数字在 `chain335.log` 里。
   - **代码复核**（只读代码）找出的问题在 exp241 修掉：释放导入的内存时，kbase 结束 DMA 映射会让 CPU 缓存失效，没写回的数据可能丢（TOTK 只在退出时释放，碰不到），现在先写回；`MEM_IMPORT` 之后映射失败会漏掉 cookie；重叠导入一次就永久关掉 `VT_TRACK`，改成同时有两个以上导入时才算；按应用的默认值加上 v15 和内存不少于 7 GB 的条件。没有修的一条：一次导入的范围里如果有两段映射到同一份物理页，按地址跟踪会看漏，TOTKDroid 不会这样用。
   - **chain335 长时间运行**（exp240，35 分钟，存档副本，脚本控制走动，l1）：整段均值只有 31.35 fps，不是驱动掉速：走了约 3 分钟后触发塞尔达的对话，脚本没有按键，一直停在对话里，游戏自己把帧间隔设成 2（30 fps），GPU 只有 320–580 MHz。按游戏的帧间隔分开算，走动时 49 个采样均值 59.35 fps，剧情里 1044 个采样均值 30.04 fps。GPU 内存 240 s 到 1921 s 一直是 1685 MiB，可用内存 3.8–4.0 GiB，dmesg 0。真正走动的时间不够长，chain341 补一轮会按 A 推进对话的 25 分钟。
   - **chain338**（exp241，dmesg 0，已还原）：`vulkan_vtdep` 0 错（导入关、开），回归 36 过 0 败（导入开），`vulkan_hostimport` 2144 MB 0 错。新加的 DIRTY 测试（CPU 写脏 1 MiB 后立刻释放导入，200 次）在 exp240 和 exp241 上都没丢数据，所以“释放时丢脏数据”没有复现出来，exp241 的先写回只是按内核代码推断的预防措施。
   - **chain336**（exp241 对 exp236，LOR，979.2 MHz、DDR 9600，`frame_rate=120`、`vsync=0`，dmesg 0，已还原）：61.11 / 61.07 / 61.09 / 61.09 对 61.09 / 61.14 / 61.07 / 61.08 fps，没有差别；回归 36 过 0 败。主机内存导入的改动不影响 LOR。
   - **chain337**（exp250，补帧关，系统调频，`sgtotk/c337`，dmesg 0，已还原）：去掉应用自己的帧率上限后和原厂比。

     | 场景 | 我们 | 原厂 | 倍数 |
     | --- | --- | --- | --- |
     | 标题，应用默认（剧情锁 30） | 30.18 / 30.20 / 30.22 | 24.69 / 22.64 / 22.77 | 1.29（我们卡在上限） |
     | 标题，`LARECOMP_CUTSCENE_FPS30=0` | 60.00 / 60.00 / 60.00，GPU 约 645 MHz | 21.63 / 22.81 / 22.96 | 2.67（我们仍卡在 60） |
     | 世界里，`frame_rate = unlocked`、上限 120 | 104.17 / 104.71，GPU 1593 MHz 满载 | 9.10 | 11.5 |

     世界里不限帧时我们才第一次受 GPU 限制，GPU 在最高频率；原厂的 GPU 只有约 210 MHz，还是在等 CPU 拷贝。标题场景以前和原厂持平（约 23 fps），是因为两边都走拷贝。
   - 标题场景的 30 fps 是应用故意锁的：TOTK 剧情里有些动画按帧数走，超过 30 fps 就快放（TOTKDroid `runtime/nvn/objects.c` 的注释）。`LARECOMP_CUTSCENE_FPS30=0` 那两行只说明驱动的余量，不能当成建议的设置，驱动也不替应用关。
   - 装进应用自己的驱动槽后复测（exp250，不设任何属性，不指定驱动路径，系统调频）：应用日志里由 adrenotools 载入，2144 MB 客体堆自动导入，世界里 35 个采样均值 60.00 fps、最低 59.9；标题场景 30.21 fps；dmesg 0。

134. **驱动自己补帧：TOTK 世界里游戏保持 60 fps，屏幕每秒显示 120 帧**（exp242–250，chain341、343–353，2026-12-19）。开关 `PANVK_G2_FRAMEGEN`，默认关；关的时候加载器完全不动。
   - **为什么做在驱动里**：应用自带的补帧（LSFG）只有 TOTKDroid 有；放在驱动的画面提交里，用我们驱动的每个游戏都能用。原厂的硬件光流用不上：`vkCreateDataGraphPipelinesARM` 在自己的小工具里一直返回 -3（chain340，已停），而自己写的运动搜索已经够快。
   - **接管方式**：Android 的加载器自己实现交换链，驱动看不到 present。驱动在 `panvk_CreateInstance` 时改加载器的函数表（`g_proc_hooks`），把建窗口表面、建交换链、present 换成自己的。交换链多要 2 张图，改成 FIFO；每次 present 先交生成的那一帧，再交游戏的。任何一步出错就只交游戏自己的帧。
   - **算法**（`panvk_g2_interp.c`，`framegen/*`）：五层亮度金字塔（第 0 层是画面的 1/4），从粗到细的块匹配（前后对称搜索，候选来自上一层和上一帧），3×3 向量中值，全屏混合；不动的像素直接用当前帧，所以界面文字不糊；画面切换时不插值。3408×2272 全分辨率的 GPU 时间：979 MHz 2.7 ms，1593 MHz 约 1.6 ms，493 MHz 约 5 ms。
   - **画质**：拿平板录的真实 60 fps 转镜头画面（`c345/r0.mp4`），去掉中间一帧再生成回来，和真实帧比。60 帧平均：生成 38.8 dB，前后两帧平均 33.0，重复上一帧 30.9。这相当于 30 补到 60；60 补到 120 时位移只有一半。剩下的误差在闪动的火苗和人物轮廓一圈。合成图案的平移是 36.5 / 27.4 / 24.5 dB，平板和电脑（lavapipe）结果一样。
   - **过程里找到并修掉的问题**：
     - 屏幕停在 60 Hz（chain343）：游戏启动后会把窗口的帧率要求重置成 0，驱动改成持续要求 120 Hz（exp244）。屏幕慢于约 83 Hz 时不生成，否则会把游戏压到一半。
     - 提交时的 CPU 等待：以前一次提交只要等一个外来信号，就在 CPU 上等全部信号。exp245 拆开：自己队列发出的留给 GPU 等，只有外来的在 CPU 上等。这段代码所有游戏都走。
     - **GPU 复位**（chain345，exp245，开始录屏的瞬间，`GPU_SHAREABILITY_FAULT` 0x88）：我们导入屏幕缓冲时没带 `COHERENT_LOCAL`，同一块内存在系统合成器（原厂驱动）那边是带的；两边 GPU 同时读就出错。抓原厂的 `MEM_IMPORT` 得到标志 0x80f，exp247 改成一样。之后 chain346、chain347 里截图、录屏都没有再出错。
     - 每帧卡 10 ms，游戏掉到 54 fps：`BufferQueueProducer::queueBuffer` 对以 EGL 身份连接的窗口，会等上一张缓冲画完。驱动把连接身份换成 MEDIA。exp246 没生效，因为 Android 17 的加载器用新的窗口操作号 57 来连接，不是旧的 13；exp248 两个都拦，present 一次从 10.2 ms 降到 0.44 ms。
     - 30 fps 的场景里两帧挤在相邻的两次刷新，间隔 8 ms 和 25 ms 交替。exp248 在游戏慢于“每两次刷新一帧”时给缓冲设显示时间，让两帧隔半个周期。
   - **chain347**（exp248，系统调频，30 s 采样，`sgtotk/c347`，dmesg 0，已还原）：

     | 轮 | 游戏自己的 fps | 30 s 内屏幕显示的帧数 | 相邻两帧的间隔 | GPU 平均频率 |
     | --- | --- | --- | --- | --- |
     | q0 关，站着 | 60.00 | 1802 | 16 ms | 925 MHz |
     | p3 开，站着 | 60.00（最低 60.00） | 3604 | 8 ms（3603 次） | 1113 MHz |
     | r3 开，转镜头并录屏 | 59.99（最低 59.90） | 3603 | 8 ms（3601 次） | 1152 MHz |
     | w3 开，走进 30 fps 的剧情 | 31.47 | 1992 | 16 ms 1527 次，8 ms 448 次，更长的 30 次 | 608 MHz |

     w3 的采样里有一段是 60 fps 的走动，8 ms 那些来自那里。chain344（exp244）同样的 w3 是 8 ms 1255 次、24 ms 以上 561 次。
   - 代价：耗电（见 chain352），多约半帧到一帧的延迟（估计，没有测）。
   - **chain348**（exp248 对 exp241，`sgtotk/c348`，dmesg 0，已还原）：补帧关着时没有回归。`vulkan_hostimport` 0 错（200 次释放没有丢数据），`vulkan_vtdep` 0 错，回归 36 过 0 败。LOR 979.2 MHz：61.08 / 61.07 / 61.05 / 61.08 对 61.09 / 61.15 / 61.08 / 61.08 fps，每 31.6 万三角形 `GPU_ACTIVE` 14.135 / 14.126 / 14.110 对 14.117 / 14.121 / 14.145 M。
   - **小米的系统限帧**（chain348 的 g3、chain350）。LOR 开补帧后只剩 30.5 帧自己的加 30.5 帧生成的，present 一次 22–31 ms。抓 present 线程的栈，停在 `libmigui.so` 的 `android::MiSurfaceImpl::doDynamicFps()`（从 `Surface::hook_queueBuffer` 进来）的睡眠里：系统按应用限制每秒能交多少张缓冲，配置是 `/data/system/mcd/df` 里的一行 `io.github.freefrank.lostodyssey 60`，由小米的游戏加速（Joyose）写，运行中会在 60 和不限之间切换。生成的帧也算数，所以自己的帧被挤掉一半。TOTK 不在限制之列。
     - 这也说明以前 LOR 在 `frame_rate=120`、`vsync=0` 下量到的约 61 fps（我们和原厂都是，§129）是系统的上限，不是 GPU 的极限。每三角形计数器的结论不受影响。
     - exp250：连续 8 对帧的提交各超过 4 ms，就暂停生成 5 秒，之后每次重试还被限就加倍，最长 80 秒；连续 300 对正常后重新从 5 秒算。不去绕开系统的限制。
   - **chain351**（exp250，LOR，系统调频，用户的设置，20 s 采样，`sgtotk/c351`，dmesg 0，已还原）：关 59.77 / 59.71 fps，开 59.48 / 59.71 fps（exp248 是 30.5）。限制撤掉的几秒里 LOR 能生成，但它本身快把 GPU 用满，自己的帧降到约 47，加上生成的约 93 帧。每次重试要付 8 对被拖住的帧（约 0.25 秒），最密时 5 秒一次，之后最多 80 秒一次。所以 LOR 上开补帧没有好处，只是不再减半。
   - **代码复核**（独立只读）找出的问题在 exp249 修掉：断开连接时只有连接时改过身份的窗口才改；交换链被替换或 present 失败后不再碰它的图和窗口；生成帧的 present 出错会报给应用；新交换链把显示时间恢复成自动；一次 present 多个交换链时不拿旧图来插。没有改的一条：应用会看到比它要的多两张图。
   - **chain349**（exp250，TOTK 世界里，补帧开，`sgtotk/c349`，dmesg 0，已还原）：补帧时按 Home 回桌面再切回来，三次。进程没变，没有新的 tombstone；每次回来都新建交换链，之后 5 秒内回到 60.0 帧自己的加 60.0 帧生成的，present 一次 0.28 ms。采样里 54.51 fps 的均值包含了三次在后台的时间。
   - **chain341**（exp250，补帧开，系统调频，`sgtotk/c341`，dmesg 0，已还原）：25 分钟走动，不时按 A，存档副本。游戏按自己的帧间隔分开算：每两次刷新一帧时 609 个采样均值 59.44 fps（其中 591 个不低于 59），剧情和对话里（锁 30）190 个采样均值 30.75 fps。整段平均自己的 52.2 帧加生成的 52.1 帧，跳过 0 帧，没有一次误判成系统限帧。GPU 内存 240 s 后一直是 2203–2208 MiB，可用内存 3.4–3.6 GiB，没有增长。GPU 平均 978 MHz。
   - **chain349 加长**（exp250，`SWAPS=7`，dmesg 0，已还原）：驱动的窗口和交换链表各 4 格，三次切换刚好用满，看不出漏。切七次（共 8 个交换链），每次都恢复，最后仍是 60.0 + 60.0 帧、present 0.26 ms，没有漏格。
   - **chain352**（exp250，TOTK 世界里站着，系统调频，每轮 90 s，`sgtotk/c352`，dmesg 0，已还原）：充电器输入加电池放电的总功率，电池电流的方向用电量计核对过。

     | 轮 | 补帧 | 游戏 fps | GPU 平均频率 | 总功率 |
     | --- | --- | --- | --- | --- |
     | n1 | 关 | 60.00 | 915 MHz | 8.25 W |
     | y1 | 开 | 60.00 | 1197 MHz | 9.98 W |
     | n2 | 关 | 60.00 | 926 MHz | 6.74 W |
     | y2 | 开 | 60.00 | 1113 MHz | 8.40 W |

     两对都是开着多约 1.7 W（约 23%）。两对之间整机功率差 1.5 W，只有同一对里的差可信；充电器转换的损耗也算在里面。
   - **chain353**（exp250 对原厂，世界里一直把右摇杆推向右，视角不停地转，系统调频，存档副本，每轮约 60 s，`sgtotk/c353`，dmesg 0，已还原）。以前和原厂的对比大多站着不动；用户提醒可以模拟右摇杆。截图确认两边都在转。

     | 轮 | 设置 | fps 均值 | 最低–最高 | GPU 平均频率 |
     | --- | --- | --- | --- | --- |
     | m1 / m2 我们 | 默认 | 59.99 / 60.00 | 59.5–60.5 | 772 MHz |
     | v1 / v2 原厂 | 默认 | 11.81 / 11.46 | 3.8–23.4 | 245–280 MHz |
     | f1 我们，补帧开 | 默认 | 59.99，屏幕 60 s 显示 7202 帧 | 59.6–60.0 | 1062 MHz |
     | x1 我们 | 不限帧，上限 120 | 110.89 | 98.0–118.8 | 1593 MHz |
     | y1 原厂 | 同上 | 12.56 | 6.0–17.7 | 306 MHz |

     默认设置 5.2 倍，不限帧 8.8 倍。原厂转起来比站着（7.3）快，因为有些朝向要画的东西少。
     - 脚本输入按游戏帧数计时，原厂帧少，开始转的帧号要早（1400，世界约在第 1290 帧出现）；第一次写成 1700，原厂大半采样还站着，那轮作废。
     - 转动时补帧的画质（f1 的 120 fps 录像，240 帧）：没有重复帧；背景每帧平移 11.2 / 11.1 像素（单双帧），间隔均匀；清晰度单双帧差 4%；放大看人物轮廓没有重影。转动时生成一帧的 GPU 时间 3.2–3.4 ms（站着 2.7）。
135. **TOTK 世界里的画面 glitch：原厂有的两种来自应用的拷贝模式，内存导入下没有；剩下的单帧缺物体是应用跳过绘制，驱动没有合适的办法修**（chain354–370，2026-12-19 到 20）。用户报告游戏场景有 glitch，原厂也有。
   - **怎么找**：`screenrecord` 录我们和原厂站着、转视角、走进第一段过场（走动脚本 `1400:STICK_UP:60000`，走到塞尔达说话为止），再用新工具 `tools/flicker.py` 找“这一帧和前后两帧都不同、而前后两帧彼此相同”的块。标出来的帧要自己看：火把的火焰、镜头切换、新出现的文字也会被标出。
   - **原厂的两种**（chain355 的 t、u）：过场里有几帧人物和被照亮的地面整块掉成黑方块（例如 `u-a` 第 91、133、206 帧）；转视角时光照逐帧跳变，两段约 16 秒的录像里整屏亮度突变 37 次和 40 次。
   - **原因是拷贝模式**（chain358，exp250，同一段过场）。镜头基本不动的对话段最好比：

     | 录像 | 模式 | 内容不同的帧 | 有明显闪烁块（> 12）的帧 |
     | --- | --- | --- | --- |
     | `g-d` / `g-e` 我们 | 导入（默认） | 444 / 445 | **0 / 0** |
     | `k-c` 我们 | 拷贝（`PANVK_G2_HOST_IMPORT=0`） | 135 | 92 |
     | `u-b` 原厂 | 拷贝（只能如此） | 126 | 94 |

     拷贝模式下人物还丢掉卡通光照，头发和布料发灰，`k-b` 第 54 帧整屏掉成黑方块，和原厂一样。应用文档里也写过拷贝模式在 Mali 上会闪光照、出黑方块。两个驱动的表现一致，所以不是某个驱动画错。
     用户之前装在应用里的驱动（cbb43fc，12 月 2 日）日志里是 `no heap import`，同样只能走拷贝。它这一轮在载入时就被脚本的显存看门狗停掉（GPU 内存 5.8 GiB），没有录到，所以“旧驱动也这样闪”是按模式推断的。exp250 换进驱动槽以后，应用只被测试脚本启动过。
   - **导入模式剩下的一种**：某个物体缺一帧。`g-a` 第 75 帧林克的两条腿不见了，第 443 帧塞尔达的两只眼睛不见了，前后帧都正常。应用第一次用到一个着色器程序时交给后台线程去载入，这次绘制直接跳过，一点不等；管线那一步才有每帧 4 ms 的等待（日志里 512 次等到了 504 次）。
     chain359 从世界出现算起（约 130 s，冷 = 管线缓存作废，热 = 用前一轮留下的缓存）：

     | 轮 | 设置 | 跳过的绘制 | 建的管线 | 最长一帧 | fps |
     | --- | --- | --- | --- | --- | --- |
     | h | 默认，冷 | 365 | 454 | 41 ms | 52.92 |
     | w | 默认，热 | 637 | 464 | 55 ms | 52.90 |
     | s | `LARECOMP_SYNC_SHADERS=1`，不用管线缓存 | **0** | 523 | 47 ms | 52.81 |
     | f | 默认，热，补帧开 | 359 | 562 | 39 ms | 52.64 |

     热缓存不减少跳过，40 条记录里 38 条的原因是 “shader still building”，所以和我们的编译速度、管线缓存都没有关系，原厂也一样。fps 的均值包含锁 30 的过场。
     录像核对：s 轮的日志记的是跳过 0 次，看过的几处（例如塞尔达的眼睛）物体都在，没有逐帧看完整段；默认的几轮每次缺的东西不一样（林克的腿、塞尔达的眼睛、火把的柄、肩上的披风），因为哪个程序没赶上每次不同。
   - **试过让驱动替它打开“等待着色器”，撤回了**。应用在驱动加载之后才读 `LARECOMP_SYNC_SHADERS`，所以驱动可以像打开导入那样替它设上（exp251，只编了，没有上机，代码没有提交）。但第一次进新地方时代价太大：chain360（exp250）关掉应用的管线缓存和 SPIR-V 缓存，同一段路：

     | 轮 | 设置 | 跳过的绘制 | 最长一帧 | 超过 40 ms 的 2 s 时段 |
     | --- | --- | --- | --- | --- |
     | a1 / a2 | 默认 | 3971 / 4163 | 210 / 177 ms | 6 / 6（共 62） |
     | b1 / b2 | 等待着色器 | 0 / 0 | **4564 / 4938 ms** | 12 / 13（共 38、36） |

     走动中多次卡住 1–5 秒。卡的是应用自己把 Switch 的着色器翻译成 GLSL 再编成 SPIR-V，不是驱动的编译器：只关管线缓存、由驱动重编全部管线的 s 轮最长一帧只有 47 ms。`NO_SPIRV_CACHE` 连同一次运行里重复用到的着色器也会重编，所以比真正的第一次略重，但量级不会变。
     应用的“管线预热”（`LARECOMP_PIPE_PREWARM`）也不行：它只预建已经载入过的程序的管线，作者的发行说明也写了不减少跳过。
     结论：去过的地方想完全不缺物体，可以在应用的视频设置里打开“等待着色器”，代价是第一次见到的着色器会卡住；默认保持关。
   - **切镜头后人物火光闪一帧，是我们的导入模式带来的；驱动已修（exp252，`PANVK_G2_IMPORT_CLEAN`，默认开）**（chain361–370）。过场切到塞尔达背影那个镜头后的头几帧里，有时有一两帧人物被火把照亮的一侧突然变亮变白（脸上同一块的平均色 165/121/40，正常 152/101/26），背景不变。exp250 的 25 段录像里有 7 段出现（28%），出现在切镜头后的第 0–3 帧。
     - 原因：人物材质的灯光参数在一个 880 字节的 uniform 里（cb13），第 0–35 行由游戏的 CPU 写，第 36–54 行每帧由一次 304 字节的 GPU 拷贝写入，两个缓冲轮流用。拷贝还没完成时，应用不再复制这段内容，而是让绘制就地读导入的客体堆（`exec.c` 的 `guest_copy`），但这条路没有登记“GPU 要读”，于是应用不会在提交前把 CPU 缓存写回内存。GPU 不看 CPU 缓存，读到的是旧值，要等缓存行自己被换出才更新。
     - 证据：切镜头时（应用第 2495–2497 帧）第 0 行从 `8.8 8 8` 变成 `6.5 5 5`。chain364 正常速度下逐帧记录 CPU 看到的内容：闪的那两轮（g3、g7）和正常的轮（g1、g4）完全一样，从切镜头那帧起就是新值，而画面是按旧值打光的。第 0 行正是片元着色器里的颜色倍数。
     - 修法：驱动记住导入内存的 GPU 地址和主机地址。绑定描述符集时，动态 uniform 落在导入内存里就把这段 CPU 缓存写回（`dc cvac` 加 `dsb sy`）；非动态的在写描述符时做。同一命令缓冲里最近 4 段不重复写。没有导入内存的应用直接返回。游戏里实际走到的只有 880 字节这一段动态 uniform。
     - 对照（chain367，exp252，30 轮都是 30.00 fps，dmesg 0，已还原）：开着修复录了 20 段，1 段录早了没有切镜头，**其余 19 段 0 次闪**；关掉（`PANVK_G2_IMPORT_CLEAN=0`）10 段里闪 1 次。只看这一轮，1/10 对 0/19 说明不了什么（单侧 Fisher p = 0.34）；和之前 exp250 的 25 段合起来是 8/35 对 0/19（p = 0.023），但那些不是同一天交替跑的。
     - 机制的直接测试（chain368，`vulkan_hostimport` 新加的 UBO 两行）：CPU 写导入内存里的 880 字节 uniform（前 36 行），不清缓存；后 19 行由同一命令缓冲里的 GPU 拷贝写；计算着色器把读到的内容写出来比较。动态和非动态描述符各 2000 轮：

       | 驱动 | 读到 CPU 旧值的轮数（动态 / 非动态） |
       | --- | --- |
       | exp250 | 2000 / 2000 |
       | exp252，`PANVK_G2_IMPORT_CLEAN=0` | 2000 / 1999 |
       | exp252，=1 / =2 | 0 / 2000，2000 / 0 |
       | exp252，默认（跑两遍） | **0 / 0**，0 / 0 |

       非动态那一列的 0 有条件：测试每轮在 CPU 写完之后重写一次描述符。应用只改内容、不重写描述符时，位 1 不会再清一次。TOTK 里走到的只有动态这条路。

       GPU 拷贝写的那几行没有一轮出错，清缓存不会盖掉它们。TOTK 里只有约三成录像能看到，推测是缓存行多半在 GPU 读之前已经被换出（没有直接量过）。
     - 回归（chain368）：36 项通过，`vtdep` 0 错。LOR（979.2 MHz，120 / vsync 关）exp250 61.14 / 61.09 fps，exp252 61.07 / 61.15 fps；每帧 `GPU_ACTIVE` 14.217 / 14.217 对 14.234 / 14.257 M（+0.2%，LOR 不导入内存，这段代码直接返回）。dmesg 0，已还原。
     - 代价（chain369，TOTK 世界里一直转视角，不限帧，上限 120）：exp250 111.67 / 110.36 fps，exp252 111.50 / 109.93 fps，差 0.3%，比同一驱动两轮之间的差小；默认设置 60.00 fps（最低 60.0）。dmesg 0。
     - 再找别的单帧 glitch（chain370，exp252，等待着色器打开，过场、对话、走动、攀爬、转视角共约 230 s，跳过绘制 0）：新工具 `tools/stillflip.py` 只判断镜头基本不动的帧，8604 帧里判断了 6079 帧，命中 4 处，看图都是火把的火苗；一次整屏变黑是过场的淡出。镜头移动的约 2500 帧没法自动判断，抽看命中最强的 5 处，都是正常的动作。
     - 走过的弯路：一开始按录像结束时刻倒推切镜头在第 2846 帧附近，差了 350 帧，于是以为 cb13 没有变化。用相机矩阵（cb4）定位才对上。日志里 `g3-a end [vk] t=84.4` 那行不是录像结束的时刻。
   - **世界里每帧的 GPU 开销**（chain354，站着不动，979.2 MHz，dmesg 0）：每帧 `GPU_ACTIVE` 我们 10.71 M，原厂 12.29 M，我们的拷贝模式 15.14 M；片元迭代器持平（6.29 对 6.24 M），tiler 2.66 对 1.71 M，计算 1.61 对 1.16 M。应用的逐 pass 计时（`LARECOMP_GPUPROF_AT`）里我们的 pass 大多是原厂的 1.3–1.8 倍，计算派发更多，但那种计时在每个 pass 前后都要等 GPU 跑空，整帧计数器不支持“我们更慢”。屏障刷缓存只占 1.3%（`CACHE_FLUSH_CYCLES` 137k）。没有继续做。
   - 走过的弯路，不要重开：石头上的漩涡纹是贴图本来的画法（从游戏内存里解出贴图核对过），不是采样错误；人物腿边的浅色矩形是石板的边。
136. **Eden 试跑一个小游戏（Metal Dogs，754 MB，exp252），2026-12-20**。用户要求用 Eden 和新驱动试试。脚本在 `tools/device/eden/`。
   - 日志确认用的是我们的驱动（`Report: Driver: panvk 26.99.99`；另一行 `Vulkan Driver: 56.0.0` 是界面查的系统驱动）。标题、菜单、对白、第一个 3D 场景画面完整。走动加开火 31 s：1845 帧，帧间隔 1813 次是 16 ms，GPU 平均 702 MHz，dmesg 0。60 fps 是游戏的上限。
   - **原厂驱动在 Eden 里跑这个游戏是黑屏，所以没法比帧率**（只在 Eden 限速关掉时试过原厂，限速开着没有试）。用户在对照途中报告黑屏（有声音，操作有反应，屏幕不显示），先误判为载入时的黑底。重跑三轮：exp252 限速开（o1）、exp252 限速关（o2）、原厂限速关（v1）。进场景后的截图平均亮度 o1、o2 是 41–58，v1 的两张都是 0.1；用户同时拍的照片里屏幕全黑，只有 Eden 的 `FPS: 213.6` 和版本字样。屏幕这一侧没有问题：显示 HAL 里游戏画面层一直由 DPU 直接扫描输出，面板计数 `esd_times`、`te_lost_times`、`underrun_times` 都是 0。原厂为什么画不出来没有查（不归我们修）。
   - 第一次对照里原厂“站着约 60、走动约 120 fps”的数字作废：当时没有看原厂那一轮的截图，量到的多半是黑屏。exp252 去掉限速走动时 1590 帧 / 约 13 s，到了屏幕 120 Hz 的上限。
   - 测完 Eden 换回用户原来的 `test62`。注意：Eden 用系统驱动启动时会清空 `files/gpu_driver`，还原脚本要按目录的属主写回文件，不能按原来的 so 取。
   - Eden 的按键只绑在用户的 GameSir 手柄上，`input gamepad keyevent` 没有作用；用 `/system/bin/uinput` 建一个同 vid/pid 的虚拟手柄可以按（JSON 里的事件类型和键码要写数字）。测完已删。
137. **审计里的三个旧错误（exp253），2026-12-20**。[AUDIT-2026-12-10](AUDIT-2026-12-10.md) 的 58 条没有一条上机复现过。先写测试、在 exp252 上看到它出错，再改驱动。测试是 `tools/vulkan_order.c`（`tools/order-build.sh`）。
   - **空提交提前发信号**（`empty-submit-early-signal`）。没有命令缓冲的提交，fence 和信号量只等它自己的 wait，不等同一队列里更早、还没跑完的提交；应用看到 fence 就可能重用 GPU 还在读写的内存。任务约 100 ms，fence 在 12 µs 时就触发：

       | 用例（每个 20 次，数字是提前触发的次数） | 原厂 | exp252 | exp253（50 次） |
       | --- | --- | --- | --- |
       | 信号量早已触发，后面有一个在跑的任务 | 0 | 20 | 0 |
       | 信号量属于在跑的任务，后面又提交了一个 | 0 | 20 | 0 |
       | 信号量就属于最后一个任务（常见情况） | 0 | 0 | 0 |

       修法：队列里还有 wait 没覆盖到的提交时，把最后一次提交的 fence 并进去。常见情况不加任何系统调用，`vkQueueSubmit` 仍是 20–21 µs；另外两种从 6–22 µs 变成约 70–100 µs。安卓的上屏走 `copy_sync_payloads`，不经过这里。
   - **顶点 shader 的 `gl_ViewIndex`**（`v15-preload-mask-drops-primid-viewid`）。预载掩码漏了 r31，multiview 下读到旧值，两层的 4096 个像素全错（片元里的 `gl_ViewIndex` 是对的）。原厂编译出来的同一个 shader 从 r4 读它（`VSC_VIEW_MASK=3 vulkan_vscompile`），照此补上后全对。其他 shader 不受影响：107 个 TOTK 顶点 shader 在两个驱动上编译，pipeline cache 只有第 16–31 字节（驱动标识）不同。同一条里的片元 `PrimitiveID` 不用管：没有几何和曲面细分着色器时，合法的程序走不到。
   - **队列组出错后 sync file 一直不触发**（`kcpu-cqs-never-satisfied-after-group-termination`）。kbase 结束队列组以后，KCPU 队列里等它 seqno 的 fence 没有人来满足，同一设备后面的 fence 都被挡住，约 10 秒后内核复位整个 GPU（2.26 见过）。现在事件线程收到出错通知时由 CPU 把 seqno 补到位，再用 `KBASE_IOCTL_CS_EVENT_SIGNAL` 叫醒内核。没有真的让 GPU 出错来测：`KBASE_CSF_TEST_LOST=n`（要开 `PANVK_G2_DIAGNOSTICS`）把第 n 次提交扣下不给 GPU，200 ms 后按收到出错通知处理；`-n` 是旧做法。旧做法 3 秒后 sync file 还没触发，现在 201 ms 触发，下一次提交返回 device lost。
   - 验收（chain371）：新测试全过；`hostimport` 0 错；`vtdep` 0 错；回归 44 项全过，包括第一次和默认的 36 项一起跑的 8 项深度 / 模板读回（`depthrb`，原厂 8 项也全过，说明期望值是对的）。dmesg 0，已还原。
   - LOR（979.2 MHz，120 / vsync 关，三对，exp252 / exp253）：69.38 / 69.31、69.60 / 68.87、61.18 / 61.12 fps。每帧 `GPU_ACTIVE` 平均 14.109 对 14.170 M（+0.4%），同一驱动几轮之间自己差 0.6%，看不出变化。前四轮约 69、后两轮约 61，两个驱动一样，是系统限帧有没有生效，不是驱动。LOR 的 shader 没有逐个比对机器码。
   - TOTK 世界里一直转视角，不限帧（上限 120）：exp253 111.25 / 111.26 fps，exp252 111.42 fps；默认设置 60.00 fps（最低 59.9）。换进 TOTKDroid 的驱动槽后用应用自己的方式加载核对过：2144 MB 堆已导入，60.0 fps，dmesg 0。
   - **审计剩下的**。脚本类的几条 `87a2451` 早就修了，HANDOFF 一直没有更新。`afbc-z24-copy-fault-reenabled`：没有复现。`depthrb` 加了 `X8_D24`，上传、渲染、读回都对，没有 GPU 错误。当时深度图确实是 AFBC：`MALI_G2_TILES_COMPRESSION=default` 打印的分配是 8,282,112 字节，装不下不压缩的每像素 4 字节（10,045,440）。只测了 1920×1308、单层单 mip。IRD 乒乓（`ird-wb-pingpong-untested`）在现在的默认值 59 上补跑了 `vulkan_ird`（1920×1080，8 轮）：`totk`、`full`、`lor2` 三种屏障、三个模式都是 0 个错像素。去掉屏障时模式 1（先读后写）错 160,624 个，说明这个模式测得出问题；模式 0、2 去掉屏障也不出错，不能当证据。原厂在 `totk` 屏障下模式 1 错 149,296 个（2.7 已经见过）。三输入 min/max 的 NaN 用例在 `fsrun_minmax3` 里有。没有修的：`blend-sample-id-r29-not-reserved`（MSAA 加 blend shader 加高寄存器压力才会出错，给所有片元 shader 留出一个寄存器会伤性能，搁置）；`two-devices-steal-notifications`（同一进程两个设备，其中一个出错时另一个设备的线程可能读走通知）；tiler heap 用尽时 `SHARED_SB` 的行为（测它可能把 GPU 卡死，不测）；其余是内存不足、超时这类少见路径。
138. **户外第一次和原厂对比：13–18 倍；监视堡只有约 31 fps，三分之一的 GPU 时间花在一个溢出 1.2 万条的片元 shader 上**，2026-12-20。
   - **怎么到户外**。平板上只有开头山洞的存档。`tools/totk_savepos.py` 在存档副本里改 `PlayerStatus.SavePos`、`Sequence_CurrentBanc` 和剧情标记（只改位置时游戏会白屏，每 8 秒把林克送回去），用 `LARECOMP_SAVE_DIR` 让应用读副本。原存档没有动过（md5 核对一致）。
   - **对比（chain372，系统调频、应用默认设置、站着不动，各一轮）**：

       | 地点 | 原厂 fps | exp253 fps | 倍数 | exp253 的 GPU 频率（平均） |
       | --- | --- | --- | --- | --- |
       | 监视堡 | 2.24 | 30.69（最低 29.9） | 13.7 | 1593 MHz（最高档） |
       | 卡卡利科村 | 3.06 | 43.80（最低 41.5） | 14.3 | 1545 MHz |
       | 海拉鲁平原 | 3.27 | 59.88（最低 57.9） | 18.3 | 1565 MHz |
       | 第一座空岛 | 4.57 | 60.00（上限） | 13.1 | 972 MHz |
       | 监视堡，一直转视角 | 无效 | 34.93（最低 31.6） | – | 1480 MHz |

       原厂那一轮转视角无效：应用按帧号触发输入，原厂 2 fps 时没走到那一帧。原厂全程有 `mali-compiler` 线程占满一个核，监视堡每帧跳过 11 个 draw（应用显示“着色器还在编译”），画面偏暗。
   - **监视堡受 GPU 限制（chain373，exp253）**：锁 1593 MHz 加 DDR 9600 是 41 fps，系统调频下 DDR 平均只有 4763，是 30.7 fps。去掉顶点队列的等待（`PANVK_G2_VT_TRACK=14`，只用来估价）41.22，没有收益。238 MHz 下的每帧计数器，原厂 / 我们：`GPU_ACTIVE` 27.5 / 33.5 M，`ITER_FRAG` 12.0 / 26.0 M，`ITER_TILER` 2.6 / 5.5 M，发射槽 151 / 220 M，`LS_MEM_WRITE_FULL` 0.65 / 1.9 M，`DIVERGED` 2.3 / 7.2 M。
   - **最贵的 pass 只有 11 个 draw**（`LARECOMP_GPUPROF_AT` 加 `tools/totk_passes.py`，chain374 按 draw 列出）：238 MHz 下 50.8 ms（全帧 153 ms），1593 MHz 下 8.64 ms（全帧 24.4 ms）。它们用同一个片元 shader（地形材质贴花，应用里的编号 `65e594e0de0b86a8`）。应用把它翻译成一个状态机：`for (…) switch (pc) {…}`，2691 行、93 个状态，`pc` 的去向存在两个数组里，十几处跳转表的目标从常量缓冲读。我们的二进制 `bc4e9abd` 有 15,197 条指令，其中 7248 条 `LOAD`、4935 条 `STORE` 是寄存器溢出。原厂编译器在测试时间里没有编完它，这 11 个 draw 就是它跳过的那些。
   - 同一轮抓到的 811 个二进制（`tools/spillscan.py`）：共 396,384 条指令，溢出 13,024 条 `LOAD`、10,122 条 `STORE`，上面这一个就占了一半以上。其次是 `79d048bc`（3920 条里 714 / 704）、`cdf31630`（3328 条里 623 / 201）、`ed130a46`（3840 条里 495 / 264）、`e7e47a5d`（2832 条里 391 / 166）。
   - 另一条线索没有查：户外各处 tiler 阶段约占 GPU 时间的 30%，多半在等位置 shader，核心大部分时间空着。
139. **监视堡 31 → 40.5 fps：溢出值共用栈槽；顺带发现 v15 上 `dFdx` / `dFdy` 一直算错（exp257–exp259）**，2026-12-20。
   - **先估上限（chain375，exp253，系统调频）**：§138 那 11 个 draw 跳过不画（`PANVK_G2_SKIP_FS=121600`）是 41.59 / 41.51 fps，照常画是 30.65 / 31.19。把这个 shader 修好最多到约 41.5 fps。同一轮用 `PAN_G2_LINK_VARY=6`（只改编译器 key）让所有 shader 重新编译，导出 762 个二进制、743 个 SPIR-V 和大 shader 的 NIR，供离线重放。
   - **溢出为什么这么多**：每个溢出的值有自己的栈槽，连同一组 phi 的来源和结果也不共用。状态机的每条边都要把几十个变量从一个槽搬到另一个槽，`decal` shader（`fs-4-bin121600.nir`）里这种搬运有五千多次。
   - **改法一，`PAN_G2_SPILL=1`（默认）**：互不冲突的 phi 来源和结果合并成一个槽，不会同时存活的值共用内存（`bi_lower_spill.c`，`g2_assign_tls_locations()`）。配一个不依赖活跃分析的检查器（`PAN_G2_SPILL_CHECK=1`，只在本机用），故意改坏分配时它会报错。
   - **改法二，先加余量再逐个溢出**：SSA 阶段溢出后，分配器常因碎片放不下。以前第一次失败就退回逐个溢出，每用一次就填充一次，还要重建冲突图。现在余量从 2 按 4 一级加到最多 30，每级最多分配 4 轮，再和原来的方式比较，留溢出加填充条数少的。
   - **改法三，`PAN_G2_QUAD_CLPER=1`（默认）**：quad swap、常量通道的 quad broadcast、`shuffle_xor` 1–3 各用一条 `CLPER`。原来每个都展开成一个遍历活跃通道的循环，`decal` shader 里有 36 个。
   - 离线结果（本机重放，溢出 : 填充、指令数、编译时间）：

       | shader | exp253 | 现在 |
       | --- | --- | --- |
       | `decal`（新导出的 NIR，含改法三） | 5703 : 7882，16,578 条，13.6 s | 244 : 248，3019 条，约 2 s |
       | `fs-82` | 1643 : 2145，5820 条 | 276 : 172，2870 条 |
       | `vs-1-tls704`（只算改法二） | 216 : 472，3730 条，2.4 s | 93 : 70，2564 条，0.9 s |

       167 个 shader 的语料里只有带溢出的变了，检查器 0 次报错，ASAN 下也干净。
   - **`dFdx` / `dFdy` 一直算错**。`CLPER` 从 `src1` 的某个字节取通道号，选字节的字段旧 ISA 里叫 `lanes1`，v15 里叫 `lane1`。`va_v15_encode.py` 按名字转换，对不上的悄悄填默认值 0，所以常量通道号永远读成 0。`fsrun_deriv`（1920×1080）：原厂全对，exp253 有一半分量是错的，修好后全对。TOTK 的 743 个模块没有用导数；其他游戏可能受影响。现在改名的字段走对照表，v15 没有的字段只要不是默认值就拒绝编码（`FMA_RSCALE.f32` 的 `abs2`、`FADD` 的 `sticky`、`LOAD.i32` / `LD_PKA.i32` 的 `lane`），`test_v15_encode.py` 加了两项。
   - **合成测试（chain376，exp257）**：`decal` shader 两种颜色格式、三组常量（跳转表走遍所有状态），新旧哈希全部相同；512×512 一帧从约 3 s 降到 0.03–0.05 s。旧驱动和新驱动关掉 `PAN_G2_SPILL` 时，这个用例几秒一帧，触发过 GPU 超时和复位，所以链脚本默认不再跑它们。改法三单独的作用：979.2 MHz、5 个 pass，183 / 179 → 107 ms。`fsrun_quad`：41.3 → 14.7 ms，原厂 2.5 ms。
   - **游戏（chain377，系统调频，站着不动）**：

       | 地点 | exp253 | exp257 |
       | --- | --- | --- |
       | 监视堡（旧新新旧） | 31.45 / 30.61 fps，GPU 1593 MHz | **40.03 / 40.95 fps**，GPU 1248 MHz |
       | 监视堡，一直转视角 | 34.93（最低 31.6，§138） | 37.37（最低 28.0） |
       | 卡卡利科村 | 44.80 | 44.10 |
       | 海拉鲁平原 | 59.93，GPU 1557 MHz | 59.97，GPU 1557 MHz |
       | 第一座空岛 | 60.00，GPU 972 MHz | 60.00，GPU 960 MHz |

       截图逐处对比一致，dmesg 0。238 MHz 下那个 pass 从 50.8 ms 降到 2.76 ms，整帧 153 → 90.9 ms（chain378），没有再突出的 pass。
   - **现在监视堡的渲染线程很忙（chain378，exp258）**：`simpleperf` 5 s，该线程占一个核的 86%，其中驱动 47.4%、`libmain` 39.7%、libc 6.8%、内核 3.5%。驱动部分很分散（`tools/cpuprof_syms.py`）：`prepare_push_uniforms` 3.7%、`cs_load_to` 3.2%、绑定顶点缓冲 2.5%、原子加 2.2%、缓存写回 2.2%。每帧约 4000 个 draw，每个约 2.5 µs。§91、§120 说录制时间不影响帧率，是在 GPU 受限的场景测的。
   - 构建偶尔失败：`panfrost_compile` 编译 v7 的内置 shader 时报 `list_validate` 断言。单独重复约 240 次、ASAN 下 160 次都没有出现，原因没有找到；v15 不受影响的证据只有上面的语料和 ASAN。遇到就重跑构建。
140. **户外离稳定 60 fps 差在哪（exp259–exp268），2026-12-20**。用户要求：exp259 验收后直接换上，户外要稳定 60 fps，驱动补帧也用起来。
   - **exp259 验收，已进 TOTKDroid 的驱动槽**（chain376、chain379）。合成用例和 44 项回归全过；`fsrun_quad`、`fsrun_deriv`、`decal` 的哈希和原厂或旧驱动一致；山洞里转视角不限帧 115.5 fps（exp253 113.9）；监视堡系统调频 41.5 / 42.2 fps。换槽后用应用自己的加载方式核对：60.0 fps，dmesg 0。LOR 的对照两次作废（chain379 里进不了地图，chain381 里 LOR 停在旧任务上），脚本已改，还没有重跑。
   - **不限帧的真实速度**（chain383，exp260，补帧关，应用上限 120）：

       | 地点 | 系统调频 | 只锁 DDR 9600 | GPU 1593.6 MHz 加 DDR 9600 |
       | --- | --- | --- | --- |
       | 监视堡 | 42.41 fps，GPU 平均 1191 MHz | 48.49 fps | 43.79 fps |
       | 卡卡利科村 | 39.14 fps，1280 MHz | — | 43.11 fps |
       | 海拉鲁平原 | 55.65 fps，1509 MHz | — | 60.16 fps |

       渲染线程一直占一个核的 86%–90%。锁高 GPU 频率时 CPU 频率反而降（渲染线程 2239 → 1973 MHz），反过来也一样：整颗芯片共用一份功耗。所以 **CPU 和 GPU 的活都要减**，只减一边，省出来的也会被另一边用掉一部分。
   - **GPU 侧：tiler 在等位置着色器**。同一画面、同样的三角形数和位置着色 warp 数（0.104 M），每帧：

       | 计数器（M） | 原厂 | 我们 |
       | --- | --- | --- |
       | `ITER_TILER_ACTIVE` | 2.6 | 5.5（238 MHz）、8.4（1593.6 MHz，DDR 9600）、15.4（系统调频，exp253） |
       | `PRIMASSY_POS_SHADER_WAIT` | 1.1 | 12.95 |
       | `ATTR_ISSUE` | 2.9 | 9.4 |
       | `EXEC_MSG_STALLED_ATTR` | 5.6 | 21 |

       GPU 频率越高，tiler 周期越多，说明等的是内存，不是运算。91% 的可见图元走 DVS，tiler 自己的空转只有 0.24 M。
     - 原因在反汇编里看得到：我们的位置着色器发一个读，等它回来，用掉，再发下一个。原厂先发纹理读，`LEA_BUF` 和 `LD_ATTR` 挨着发，varying 的写不等任何东西。`tools/analysis/trips.py` 按执行次数加权，每个位置 warp 平均 7.17 次串行往返；只按数据依赖，约 2 到 3 次就够（两个数都是粗估）。
     - 编译器里有三处造成这个结果：调度只看寄存器压力；`nir_opt_sink` / `nir_opt_move` 把读推到使用的地方；`va_insert_flow` 让所有内存访问排队。
     - 和以前结论的关系：§115 换的是访问指令的种类，§131 说“不是等内存”只在标题场景、不高于 412.8 MHz 时测过，`PAN_G2_HOIST` 提前的是 uniform 运算。都没有测过往返次数。
   - **`PAN_G2_LATENCY`（exp268，默认 0）**，按位打开，含义见 [KNOBS.md](KNOBS.md)。溢出时先去掉提前读（位 4）重编，还不行再去掉调度（位 2）。离线语料 137 个顶点、168 个片元着色器：全部编译通过，等待关系检查 0 错，溢出不变（3221 → 3228 条）；骨骼类位置着色器的串行往返 35 → 10、18 → 4、41 → 6；顶点着色器编译时间多 13%（值 7）到 35%（值 23）。
     - 游戏里看不出收益（chain386，exp268，录制线程开，GPU 锁 1593.6 MHz）：监视堡 0 / 7 / 0 依次是 58.52 / 52.82 / 49.55 fps。基线自己就差 9 fps（越跑越热），7 落在中间，所以默认仍是 0。值 23 那次进错了地点，作废；合成检查（chain388）值 23 全过。
   - **录制命令挪到单独的线程（`PANVK_G2_RECORD_THREAD`，exp266 起；exp269 起在 TOTKDroid 里默认开）**：监视堡、系统调频，exp262 40.99、exp266 43.16、exp267 42.47 fps；打开录制线程后 exp266 48.06、exp267 47.15 fps（+11%）。
   - **顶点着色器读贴图要不要等前面的片元写**：`PANVK_G2_VT_TRACK` 位 5 按贴图地址判断（值 34），位 4 不判断、只用来定价（值 18）。代码在 exp271，合成用例 `vtdep` 已写，还没有上平板，默认仍是 2。

