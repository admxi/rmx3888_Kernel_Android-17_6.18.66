#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# 用 CI 产物 Image/DTB + 原厂 vendor_boot.img 打包可直接刷的完整镜像。
#
# 用法:
#   tools/mk-final-images.sh <Image> <sm8650-rmx3888.dtb> <原厂 vendor_boot.img> <输出目录>
#
# 产物:
#   boot-rmx3888-6.18.66-ramoops.img          6.18 kernel-only boot（v4，ramdisk 0）
#   vendor_boot-rmx3888-6.18.66-full.img      复用原厂 vendor ramdisk/bootconfig/头部地址，只替换 6.18 DTB
set -euo pipefail

IMAGE="${1:?用法: $0 <Image> <sm8650-rmx3888.dtb> <原厂 vendor_boot.img> <输出目录>}"
DTB="${2:?缺少 DTB}"
STOCK_VB="${3:?缺少原厂 vendor_boot.img}"
OUT="${4:?缺少输出目录}"

IMAGE="$(realpath "$IMAGE")"
DTB="$(realpath "$DTB")"
STOCK_VB="$(realpath "$STOCK_VB")"
OUT="$(realpath -m "$OUT")"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$OUT"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cd "$ROOT"
./tools/make-boot-img.sh "$IMAGE" "$OUT/boot-rmx3888-6.18.66-ramoops.img"
./tools/mk-vendor-boot-img.sh "$DTB" "$OUT/vendor_boot-rmx3888-6.18.66-full.img" "$STOCK_VB"

echo "== 校验 =="
sha256sum "$OUT"/*.img
python3 tools/unpack_bootimg.py --boot_img "$OUT/boot-rmx3888-6.18.66-ramoops.img" --out "$TMP/boot" | grep -E 'kernel_size|ramdisk size|header version|command line'
python3 tools/unpack_bootimg.py --boot_img "$OUT/vendor_boot-rmx3888-6.18.66-full.img" --out "$TMP/vb" | head -25
