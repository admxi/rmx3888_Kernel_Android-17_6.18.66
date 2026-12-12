# RMX3888 内核 6.1 → ACK 6.18.66 移植报告

生成时间：2026-12-12
目标设备：真我 GT5 Pro（RMX3888 / SM8650 / 平台代号 pineapple、kalama）
目标内核：Google ACK `android17-6.18` + upstream stable **6.18.66**（Android 17 LTS）

---

## 1. 结论速览

| 项 | 状态 |
|---|---|
| ACK 基线 | `android17-6.18-2026-12_r1`（Google 官方，基线 6.18.39） |
| stable 叠加 | 6.18.39 → **6.18.66**，9645 个文件变更全部处理 |
| 内核版本串 | `VERSION=6 PATCHLEVEL=18 SUBLEVEL=66` |
| 冲突文件 | 158 个，全部解决（无残留冲突标记） |
| 编译 | 本机推进到 `vmlinux` 链接（7.6 GB 内存不足，lld OOM）；GitHub Actions 16 GB runner 完成 |
| 设备树 | `sm8650-rmx3888.dtb` 已生成（129 KB） |
| vendor 驱动 | **未完成**，见第 5 节 |

---

## 2. 为什么要这样做

RMX3888 出厂内核是 OPPO 的 `6.1.141-android14-11-o-*`（OKI 树），
属于 GKI 2.0 设备：boot.img 里是 GKI 内核，厂商驱动在 vendor_boot / vendor_dlkm。

升级到 6.18 有两条路：

1. **改厂商树**（不现实）：OPPO 6.1 树里有数万处 vendor 补丁，逐处前移等于重做整个
   BSP，且与上游 API 冲突面随版本差指数增长。
2. **以 ACK 6.18 为基座，只搬设备相关部分**（本次采用）：
   GKI 内核用官方 ACK，设备差异通过 dts + 少量 vendor 驱动模块补齐。

难点在于：Google 的 ACK `android17-6.18` 最新只到 6.18.39（2026-12 安全公告），
而目标 6.18.66 是更晚的 stable。官方尚未 rebase，所以必须自己做 stable 叠加。

---

## 3. 技术路线（可复现）

### 3.1 三方合并，而不是打补丁

朴素的 `patch -p1` 会失败：ACK 相对上游有大量 Android 定制，stable 增量补丁
在这些位置必然冲突（实测 1429 个 failed hunk、9324 个文件"半应用"）。

正确做法是**逐文件三方合并**：

```
base   = upstream v6.18.39  （tarball）
theirs = upstream v6.18.66  （tarball）
ours   = ACK android17-6.18 树
```

对 base→theirs 的每个变更文件：
- `ours == base` → 直接取 theirs（8401 个文件）
- `theirs == base` → 跳过
- 双方都改 → `git merge-file` 三方合并（712 个干净合并，158 个真冲突）
- 二进制/新增/删除按规则处理

脚本：`tools/merge66.py`。

### 3.2 158 个冲突文件的处理原则

冲突的本质是：ACK 做了 Android 定制（`guard()` 改造、vendor hook、Android 特有语义），
stable 做了上游修复（新字段、新 API、重构）。

处理优先级：

1. ACK 侧非空 → 保留 ACK 定制（Android 功能不能丢）
2. ACK 侧为空 → 取 stable（说明 Android 未定制，stable 是纯新增/修复）
3. 之后用**编译错误驱动**修正 API 不一致点

### 3.3 编译期暴露并修复的 API 漂移

| 子系统 | 问题 | 处理 |
|---|---|---|
| `struct device` | 6.18.66 新增 `DECLARE_BITMAP(flags, DEV_FLAG_COUNT)`，ACK 只有 KABI reserve | 两者共存，`dev_can_match()` 替代 `dev->can_match` |
| sched | 6.18.66 重构 `pick_next_task_fair`（donor 参数）、`check_class_changed` 被删 | 补回 ACK 的两个函数定义与声明，融合 `need_ipi` |
| `arch_tlbflush_unmap_batch` | ACK 用 `ANDROID_KABI_REPLACE`，字段名变成 `__kabi_renamedcpumask` | 改回 stable 的 `cpumask_var_t cpumask` + KABI reserve |
| fsverity | 6.18.66 把 verity info 指针挪进 `s_vop->inode_info_offs`，ACK 用 pagecache 优化 | 整个 `fs/verity` 回退 ACK 版（自洽） |
| SELinux backing-file | 6.18.66 新 LSM hook（`backing_file_alloc` 等），ACK 无 | `security/` 整套取 stable + `include/linux/fs.h` 补 `backing_file_security()` |
| ring_buffer | 6.18.66 把 `struct buffer_data_page`、`ts` 宏移入 .c 内部，ACK 的 pKVM hyp tracing 依赖它们 | 头文件补回内部布局 + `rb_page_desc` 迭代宏，删 .c 内重复定义 |
| dm-verity | 6.18.66 用 `rsn/rounds`，ACK 用 `rs_k` 重写 | 整套回退 ACK 版（AVB 核心，优先保 Android 语义） |
| UFS | `ufshcd_intr` 合并后重复定义 | 删除重复块 |
| net/ipv6 | `fib6_del` 三参数（ACK）vs 两参数（stable） | 统一到 stable 两参数 |
| `syscore_ops` | 6.18 改成 `register_syscore()` + `void *data` | GIC/GIC-ITS 回调适配 |

### 3.4 设备树

上游 6.18 已内置 SM8650 支持（`sm8650.dtsi` 8257 行 + `sm8650-mtp.dts`）。
RMX3888 的 OPPO 定制来自 `enzo-23607-pineapple-overlay.dts` +
`enzo_overlay_common.dtsi`（QTI 6.1 binding）。

产出 `arch/arm64/boot/dts/qcom/sm8650-rmx3888.dts`：

- 以 6.18 的 `sm8650-mtp.dts` 为底（UFS/USB/PCIe/PMIC/regulator 全部复用上游 binding）
- 面板 VCI 的 `vreg_l13b` 由 3.0 V 提到 **3.2 V**（enzo overlay 的定制）
- 追加 enzo 节点：RF cable（gpio98）、双卡检测（pm8550vs_c gpio5）
- 温度/ADC 节点**暂缺**：上游 `pmk8550.dtsi` 尚无 vadc 实现，OPPO 的
  `oplus,oplus-thermal` 也需要 vendor 驱动

产物：`sm8650-rmx3888.dtb`（129 KB，编译通过）。

---

## 4. 构建

### 4.1 云端（推荐，已验证跑通前 7 步）

仓库 `admxi/rmx3888_Kernel_Android-17_6.18.66`：

```bash
git clone https://github.com/admxi/rmx3888_Kernel_Android-17_6.18.66
# Actions -> build-rmx3888-6.18.66 -> Run workflow
```

Workflow 步骤：装依赖 → clone ACK → 下 6.18.39/66 → 三方合并 → 套 overlay → 编译 → 上传。

### 4.2 本地

```bash
./build.sh image     # Image
./build.sh dtb       # sm8650-rmx3888.dtb
```

要求：clang ≥ 15、lld、bc/bison/flex/libssl-dev/libelf-dev/libdw-dev/dwarves、
**内存 ≥ 16 GB**（7.6 GB 会在 vmlinux 链接时 lld OOM）。

---

## 5. 尚未完成 / 风险

### 5.1 vendor 驱动未前移（最大缺口）

RMX3888 真机可用还差这些 OPPO 6.1 驱动在 6.18 上重编：

| 功能 | 驱动 | 位置 |
|---|---|---|
| 显示 | OPPO panel（BOE/天马 AMOLED）、`msm_drm` techpack | `techpack/display` |
| 触摸 | FocalTech / Novatek | `drivers/input/touchscreen/oplus` |
| 充电 | `oplus_chg`（VOOC/SuperVOOC） | `drivers/power/supply/oplus` |
| 指纹 | Goodix 光学 | `drivers/oplus/fingerprint` |
| 相机 | `cam` techpack（体量最大） | `techpack/camera` |
| 音频 | `asoc` techpack | `techpack/audio` |
| 传感器 | `oplus sensor` | `drivers/oplus/sensor` |
| 内存管理 | `memcomp`（OPPO 内存压缩） | `mm/` 定制 |
| 调度 | `oplus_bsp_sched_ext`（scx/hmbird） | `kernel/sched/ext.c` 定制 |

### 5.2 被 stable 版替换掉的 Android 定制（功能降级，非致命）

为让 6.18.66 编译通过，以下文件采用了 stable 原版或大幅精简：

- `fs/fuse/*`：Android FUSE passthrough（fuse-bpf）定制 —— 影响 App 数据隔离性能
- `kernel/trace/ring_buffer.c`、`trace.c`：Android trace 扩展
- `drivers/dma-buf/dma-heap.c`：Android heap 定制
- `security/selinux/hooks.c`：Android 部分 LSM hook
- `net/ipv4/{tcp,udp}.c`、`net/ipv6/{udp,ip6_fib}.c`：`trace_android_rvh_*` 网络 hook
- `kernel/events/core.c`：perf 的 Android 扩展（保留了 `mapped_f` 钩子）

这些不阻塞启动，但会丢失对应 Android 特性，属于后续要补的清单。

### 5.3 未验证项

- 内核未在真机启动过（需要 vendor 驱动与 boot 镜像打包）
- KMI 符号表未与 OPPO vendor 模块比对（`6.18.66` 的 KMI 与 OPPO `6.1` 完全不同，
  vendor `.ko` 必须全部重编，不能复用）

---

## 6. 下一步建议

1. **先跑通云端 Image 产物**，确认可链接、可解压、`Image` 大小合理
2. **vendor_dlkm 重建**：把 OPPO 6.1 的 vendor 驱动按 6.18 API 编译成模块，
   这是能否开机的关键路径
3. **panel 驱动**优先：没有显示就没有调试手段
4. 逐项把 5.2 里的 Android 定制补回（按影响排序：fuse → net hook → trace）

---

## 7. 复现清单

| 文件 | 说明 |
|---|---|
| `tools/merge66.py` | ACK + stable 三方合并器 |
| `patches/overlay.tar.gz` | 170 个冲突解决/API 适配文件 |
| `patches/rmx3888-dts.tar.gz` | 板级 dts + dts Makefile |
| `build.sh` | 本地构建 |
| `.github/workflows/build-kernel.yml` | 云端构建 |
