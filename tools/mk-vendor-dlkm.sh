#!/bin/bash
# 打包 GKI vendor_dlkm 镜像（ext4，供 Android 17 GKI 设备使用）
#
# 用法: ./mk-vendor-dlkm.sh <模块目录> [输出镜像]
#   模块目录需要包含 *.ko，脚本会自动生成 modules.dep / modules.load
#
# 产物: vendor_dlkm.img（默认 64 MiB，可按需调整）
set -euo pipefail

SRCS=("$@")
[ ${#SRCS[@]} -ge 1 ] || { echo "用法: $0 <模块目录...> [输出镜像]"; exit 1; }
# 最后一个参数若是 .img 则视为输出
if [[ "${SRCS[-1]}" == *.img ]]; then
    OUT="${SRCS[-1]}"
    unset 'SRCS[-1]'
else
    OUT="vendor_dlkm.img"
fi
SRC="${SRCS[0]}"

SIZE_MB="${SIZE_MB:-64}"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

echo "==> 收集模块: $SRC"
for d in "${SRCS[@]}"; do
    find "$d" -name '*.ko' -print0 | xargs -0 -r cp -t "$STAGE"
done
COUNT=$(find "$STAGE" -name '*.ko' | wc -l)
[ "$COUNT" -gt 0 ] || { echo "错误: 没有找到 .ko"; exit 1; }
echo "    共 $COUNT 个模块"

# modules.dep 由 depmod 生成（需要内核版本目录结构）
mkdir -p "$STAGE/lib/modules/6.18.66-4k-gki"
cp "$STAGE"/*.ko "$STAGE/lib/modules/6.18.66-4k-gki/" 2>/dev/null || true
depmod -b "$STAGE" 6.18.66-4k-gki 2>/dev/null || echo "    (depmod 不可用，跳过依赖解析)"

# modules.load：Android 按此顺序加载
: > "$STAGE/lib/modules/6.18.66-4k-gki/modules.load"
for ko in "$STAGE"/*.ko; do
    basename "$ko" .ko >> "$STAGE/lib/modules/6.18.66-4k-gki/modules.load"
done

# 生成 ext4 镜像
echo "==> 生成 $OUT (${SIZE_MB} MiB)"
truncate -s "${SIZE_MB}M" "$OUT"
mke2fs -q -F -t ext4 -d "$STAGE" -L vendor_dlkm "$OUT"

echo "==> 完成"
ls -lh "$OUT"
e2fsck -fn "$OUT" >/dev/null 2>&1 && echo "    e2fsck: clean"
