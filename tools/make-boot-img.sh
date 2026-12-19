#!/bin/bash
# 打包带调试参数和首屏日志（DRM_CLIENT_LOG）的 RMX3888 boot.img（GKI header v4，kernel-only，ramdisk 0）
#
# 用法:
#   tools/make-boot-img.sh <Image> <输出 boot.img> [ramoops_mem_address]
#
# 说明:
#   - 第 3 个参数可选：原厂内核的 /proc/iomem 里 ramoops 区域的起始物理地址
#     （例如 0xa5000000）。传了就会写进 cmdline 的 ramoops.mem_address=，
#     强制本内核与原厂 6.1 内核使用同一块 ramoops 内存。
#   - 参数随镜像带 panic=10 / oops=panic / 锁死即 panic，用于抓 pstore 日志。
set -euo pipefail

KERNEL="${1:?用法: $0 <Image> <输出 boot.img> [ramoops_mem_address]}"
OUT="${2:?缺少输出文件}"
RADDR="${3:-}"

KERNEL="$(realpath "$KERNEL")"
OUT="$(realpath -m "$OUT")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

CMD="console=ttyMSM0,115200n8 androidboot.hardware=qcom console=drm_log drm_client_lib.active=log ignore_loglevel panic=10 oops=panic softlockup_panic=1 hardlockup_panic=1 panic_on_warn=1 initcall_debug printk.time=1"
if [ -n "$RADDR" ]; then
    CMD="$CMD ramoops.mem_address=$RADDR ramoops.mem_size=0x240000 ramoops.record_size=0 ramoops.console_size=0x40000 ramoops.pmsg_size=0x200000 ramoops.mem_type=2"
fi

EMPTY="$(mktemp)"
trap 'rm -f "$EMPTY"' EXIT

cd "$ROOT"
python3 tools/mkbootimg.py \
    --kernel "$KERNEL" \
    --ramdisk "$EMPTY" \
    --header_version 4 \
    --os_version 17.0.0 --os_patch_level 2026-12 \
    --cmdline "$CMD" \
    --output "$OUT"

ls -lh "$OUT"
echo "== cmdline =="
python3 tools/unpack_bootimg.py --boot_img "$OUT" | grep -E 'kernel_size|ramdisk size|header version|command line'
