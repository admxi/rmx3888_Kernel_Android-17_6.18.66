#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# 用 CI 产物 Image/DTB + 原厂 vendor_boot.img 打包可直接刷的完整镜像。
#
# 用法:
#   [AVB_KEY=/path/to/testkey.pem] [AVB_PARTITION_SIZE=201326592] \
#     tools/mk-final-images.sh <Image> <sm8650-rmx3888.dtb> <原厂 vendor_boot.img> <输出目录>
#
# 产物:
#   boot-rmx3888-6.18.66-ramoops.img        192MiB，AVB footer，boot 分区
#   vendor_boot-rmx3888-6.18.66-full.img    192MiB，AVB footer，8-FDT 宽容表
#
# 说明:
#   - 原厂 vendor_boot 是 8 个 FDT 拼接（Cliffs/Pineapple v1/v2/PineappleP/Volcano）。
#     merge-stock-dtbs.py 保留原顺序和其余平台 FDT，只替换 msm-id 0x22d 的两项为
#     我们的 6.18 DTB（各自使用原厂对应的 msm-id/board-id），这样 ABL 无论选 v1 还是
#     v2 都能选到 6.18 DTB。
#   - 冷启动需要 AVB footer（原厂 boot/vendor_boot 都有）。boot 用自签 RSA4096
#     测试密钥（解锁 bootloader 接受）；vendor_boot 按原厂用 Algorithm NONE。
#     未提供 AVB_KEY 时会临时生成 test key，只用于本次打包。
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
AVBTOOL="${AVBTOOL:-$ROOT/tools/avb/avbtool.py}"
PART_SIZE="${AVB_PARTITION_SIZE:-$(stat -c%s "$STOCK_VB")}"
mkdir -p "$OUT"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cd "$ROOT"

# 1) 从原厂 vendor_boot 取出 8-FDT blob，替换 Pineapple v1/v2 两项
python3 tools/unpack_bootimg.py --boot_img "$STOCK_VB" --out "$TMP/stock_vb" >/dev/null
python3 tools/merge-stock-dtbs.py "$TMP/stock_vb/dtb" "$DTB" "$TMP/dtb_merged.blob"

# 2) 生成 unsigned boot/vendor_boot
./tools/make-boot-img.sh "$IMAGE" "$TMP/boot_unsigned.img" >/dev/null
./tools/mk-vendor-boot-img.sh "$TMP/dtb_merged.blob" "$TMP/vendor_unsigned.img" "$STOCK_VB" >/dev/null

# 3) AVB footer：boot 自签 RSA4096；vendor_boot 按原厂 Algorithm NONE
[ -f "$AVBTOOL" ] || { echo "错误：找不到 avbtool：$AVBTOOL（可设 AVBTOOL=...）" >&2; exit 1; }
if [ -n "${AVB_KEY:-}" ]; then
    KEY="$AVB_KEY"
else
    KEY="$TMP/avb_testkey.pem"
    openssl genrsa -out "$KEY" 4096 >/dev/null 2>&1
    echo "提示：未设置 AVB_KEY，已生成临时 RSA4096 test key（仅解锁 bootloader 可用）" >&2
fi

# 原厂 boot 的 hash descriptor 属性（保持和原厂一致，便于 ABL 的 os_version/安全补丁检查）
BOOT_PROPS=(
  --prop "com.android.build.boot.os_version:14"
  --prop "com.android.build.boot.fingerprint:qti/pineapple/pineapple:14/UKQ1.231108.001/1795076488190:user/release-keys"
  --prop "com.android.build.boot.security_patch:2026-10-01"
)
VENDOR_PROPS=(
  --prop "com.android.build.vendor_boot.fingerprint:qti/pineapple/pineapple:14/UKQ1.231108.001/1795076488190:user/release-keys"
)

python3 "$AVBTOOL" add_hash_footer \
    --image "$TMP/boot_unsigned.img" \
    --partition_size "$PART_SIZE" --partition_name boot \
    --algorithm SHA256_RSA4096 --key "$KEY" \
    --salt 858f1426b402460058761bceb8ebbdda \
    "${BOOT_PROPS[@]}" \
    --output_vbmeta_image "$TMP/boot_vbmeta.img" >/dev/null

python3 "$AVBTOOL" add_hash_footer \
    --image "$TMP/vendor_unsigned.img" \
    --partition_size "$PART_SIZE" --partition_name vendor_boot \
    --algorithm NONE \
    --salt ae672f74c23a3fdb99c9ca6d09cef28c \
    "${VENDOR_PROPS[@]}" \
    --output_vbmeta_image "$TMP/vendor_vbmeta.img" >/dev/null

cp "$TMP/boot_unsigned.img" "$OUT/boot-rmx3888-6.18.66-ramoops.img"
cp "$TMP/vendor_unsigned.img" "$OUT/vendor_boot-rmx3888-6.18.66-full.img"

echo "== 校验 =="
sha256sum "$OUT"/*.img
python3 "$AVBTOOL" info_image --image "$TMP/boot_vbmeta.img" | grep -E 'Algorithm:|Rollback Index:|Image Size:|Partition Name:|Prop:' | head -20
python3 "$AVBTOOL" info_image --image "$TMP/vendor_vbmeta.img" | grep -E 'Algorithm:|Rollback Index:|Image Size:|Partition Name:|Prop:' | head -20
python3 tools/unpack_bootimg.py --boot_img "$OUT/boot-rmx3888-6.18.66-ramoops.img" --out "$TMP/boot_inspect" | grep -E 'kernel_size|ramdisk size|header version|command line'
python3 tools/unpack_bootimg.py --boot_img "$OUT/vendor_boot-rmx3888-6.18.66-full.img" --out "$TMP/vb_inspect" | grep -E 'vendor ramdisk total size|command line args|dtb size'
python3 - <<EOF
import struct
for p in ['$OUT/boot-rmx3888-6.18.66-ramoops.img', '$OUT/vendor_boot-rmx3888-6.18.66-full.img']:
 d=open(p,'rb').read(); magic,maj,minr,orig,vboff,vbsize=struct.unpack_from('>4sIIQQQ',d,len(d)-64)
 assert magic==b'AVBf', p
 print('AVB footer:',p,'orig',hex(orig),'vbmeta',hex(vboff),hex(vbsize))
EOF
