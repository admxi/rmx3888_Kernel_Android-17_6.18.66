#!/bin/bash
# 抓取 pstore/ramoops 崩溃日志（RMX3888）
#
# 用法:
#   ./dump-pstore.sh            # adb 模式（系统能起来）
#   ./dump-pstore.sh recovery   # recovery 模式（系统起不来，adb 在 recovery 下）
#   ./dump-pstore.sh fastboot   # 仅提示 fastboot 侧手段
set -uo pipefail

MODE="${1:-adb}"
OUT="pstore-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$OUT"

case "$MODE" in
adb|recovery)
    if ! command -v adb >/dev/null; then
        echo "需要 adb"; exit 1
    fi
    adb wait-for-device
    echo "==> 设备: $(adb shell getprop ro.product.device 2>/dev/null | tr -d '\r')"
    echo "==> 内核: $(adb shell uname -a 2>/dev/null | tr -d '\r')"

    # 1) pstore 原始文件（最优先，会被下次重启覆盖）
    adb shell 'ls -la /sys/fs/pstore/ 2>/dev/null' | tee "$OUT/pstore-list.txt"
    for f in console-ramoops-0 console-ramoops dmesg-ramoops-0 pmsg-ramoops-0; do
        adb pull "/sys/fs/pstore/$f" "$OUT/$f" 2>/dev/null && echo "  拉取 $f"
    done

    # 2) 当前 dmesg（如果还活着）
    adb shell 'dmesg' > "$OUT/dmesg.txt" 2>/dev/null

    # 3) 上次启动的 last_kmsg（老接口）
    adb shell 'cat /proc/last_kmsg' > "$OUT/last_kmsg.txt" 2>/dev/null
    ;;
fastboot)
    cat <<'EOF'
fastboot 侧没有通用的 pstore 读取接口。可选手段：

1) 高通 ramdump：
   fastboot oem ramdump enable
   （部分机型受限，需要解锁或工程模式）

2) 进 recovery（TWRP/OrangeFox）后：
   adb shell
   mount /dev/block/by-name/…（找到 ramoops/米分区）
   或直接 cat /sys/fs/pstore/*

3) 最关键：让内核 panic 而不是静默卡死
   在 boot 的 cmdline 里加：
     panic=10 oops=panic pstore.backend=ramoops
   这样卡死会转成 panic → 自动写 pstore → 10 秒后重启，
   重启后进 recovery 就能读到 console-ramoops。
EOF
    exit 0
    ;;
*)
    echo "用法: $0 [adb|recovery|fastboot]"; exit 1
    ;;
esac

echo
echo "==> 已保存到 $OUT/"
ls -la "$OUT"
echo
echo "提示：如果 console-ramoops 是空的，说明内核没 panic（只是 init 卡住），"
echo "      这种情况 pstore 不会有内容，需要串口或 fbcon（把 console 输出接到屏幕上）。"
