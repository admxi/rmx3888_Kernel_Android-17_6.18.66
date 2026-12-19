#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# 打包 RMX3888 vendor_boot.img（header v4，带 6.18 RMX3888 DTB）
#
# 用法:
#   tools/mk-vendor-boot-img.sh <sm8650-rmx3888.dtb> <输出 vendor_boot.img> [原厂 vendor_boot.img]
#
# 说明:
#   - 不给原厂 vendor_boot.img：vendor ramdisk 为空，只用于真机开机首屏日志
#     （DRM_CLIENT_LOG）验证，用户态不会完整启动。
#   - 给原厂 vendor_boot.img：复用原厂的 vendor ramdisk（platform/dlkm 等）、
#     bootconfig 和头部地址，只替换 DTB，可继续走完整开机。
#   - 原厂 vendor_boot 里的 DTB 是 OPPO 6.1 的，mainline msm/panel 驱动不吃
#     那套 binding；6.18 必须用 sm8650-rmx3888.dtb。
set -euo pipefail

DTB="${1:?用法: $0 <sm8650-rmx3888.dtb> <输出 vendor_boot.img> [原厂 vendor_boot.img]}"
OUT="${2:?缺少输出文件}"
STOCK="${3:-}"

DTB="$(realpath "$DTB")"
OUT="$(realpath -m "$OUT")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

if [ -n "$STOCK" ]; then
    STOCK="$(realpath "$STOCK")"
    mapfile -d '' ARGS < <(python3 "$ROOT/tools/unpack_bootimg.py" \
        --boot_img "$STOCK" --out "$TMP/stock" --format=mkbootimg -0)
    replaced=0
    for i in "${!ARGS[@]}"; do
        if [ "${ARGS[$i]}" = "--dtb" ] && [ $((i + 1)) -lt ${#ARGS[@]} ]; then
            ARGS[$((i + 1))]="$DTB"
            replaced=1
        fi
        # 原厂 vendor_cmdline 自带 nosoftlockup；调试内核要能锁死触发 panic 写 pstore
        if [ "${ARGS[$i]}" = "--vendor_cmdline" ] && [ $((i + 1)) -lt ${#ARGS[@]} ]; then
            local_cmd="${ARGS[$((i + 1))]}"
            local_cmd="${local_cmd//nosoftlockup /}"
            local_cmd="${local_cmd% nosoftlockup}"
            ARGS[$((i + 1))]="$local_cmd"
        fi
    done
    [ "$replaced" = 1 ] || { echo "错误：原厂 vendor_boot 中没找到 --dtb" >&2; exit 1; }
    python3 "$ROOT/tools/mkbootimg.py" --vendor_boot "$OUT" "${ARGS[@]}"
else
    : > "$TMP/vendor_ramdisk"
    : > "$TMP/bootconfig"
    python3 "$ROOT/tools/mkbootimg.py" \
        --vendor_boot "$OUT" \
        --header_version 4 --pagesize 4096 \
        --dtb "$DTB" \
        --vendor_cmdline "androidboot.hardware=qcom" \
        --vendor_bootconfig "$TMP/bootconfig" \
        --ramdisk_type platform --ramdisk_name platform \
        --vendor_ramdisk_fragment "$TMP/vendor_ramdisk"
fi

ls -lh "$OUT"
python3 "$ROOT/tools/unpack_bootimg.py" --boot_img "$OUT" --out "$TMP/inspect" | head -25
