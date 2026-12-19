#!/bin/bash
# 打包带调试参数和首屏日志（DRM_CLIENT_LOG）的 RMX3888 boot.img（GKI header v4，kernel-only，ramdisk 0）
#
# 用法:
#   tools/make-boot-img.sh <Image> <输出 boot.img> [ramoops_mem_address]
#
# 说明:
#   - DTB 已内置 &reserved_memory/ramoops@bffdbf000（固定原厂地址/布局），
#     正常打包不要传第 3 个参数；只有用不含 ramoops 节点的旧 DTB 时才可传
#     ramoops.mem_address 作为回退（同时会覆盖/重复 DT 节点，不推荐）。
#   - 参数随镜像带 panic=10 / oops=panic / 锁死即 panic，用于抓 pstore 日志。
set -euo pipefail

KERNEL="${1:?用法: $0 <Image> <输出 boot.img> [ramoops_mem_address]}"
OUT="${2:?缺少输出文件}"
RADDR="${3:-}"

KERNEL="$(realpath "$KERNEL")"
OUT="$(realpath -m "$OUT")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

CMD="console=ttyMSM0,115200n8 androidboot.hardware=qcom console=drm_log drm_client_lib.active=log ignore_loglevel panic=10 oops=panic softlockup_panic=1 hardlockup_panic=1 panic_on_warn=1 initcall_debug printk.time=1 pstore.backend=ramoops drm.panic_screen=kmsg"
if [ -n "$RADDR" ]; then
    CMD="$CMD ramoops.mem_address=$RADDR ramoops.mem_size=0x240000 ramoops.record_size=0 ramoops.console_size=0x40000 ramoops.pmsg_size=0x200000 ramoops.mem_type=2"
fi

EMPTY="$(mktemp)"
INFO_OUT="$(mktemp -d)"
trap 'rm -f "$EMPTY"; rm -rf "$INFO_OUT"' EXIT

cd "$ROOT"
python3 tools/mkbootimg.py \
    --kernel "$KERNEL" \
    --ramdisk "$EMPTY" \
    --header_version 4 \
    --os_version 14.0.0 --os_patch_level 2026-10 \
    --cmdline "$CMD" \
    --output "$OUT"

ls -lh "$OUT"
echo "== cmdline =="
python3 tools/unpack_bootimg.py --boot_img "$OUT" --out "$INFO_OUT" | grep -E 'kernel_size|ramdisk size|header version|command line'
