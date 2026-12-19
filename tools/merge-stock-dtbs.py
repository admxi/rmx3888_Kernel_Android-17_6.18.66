#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Build a tolerant vendor_boot DTB blob from the stock one.

Preserve the stock FDT list/order (all platforms), but replace every FDT whose
root qcom,msm-id contains 0x22d (SM8650/Pineapple) with our mainline DTB, using
the exact msm-id/board-id property values from that stock entry.  This keeps
ABL's device/revision selection working for both Pineapple v1 (0x10000) and
v2 (0x20000).
"""
import os, shutil, struct, subprocess, sys, tempfile

def main():
    if len(sys.argv) != 4:
        sys.exit(f"用法: {sys.argv[0]} <原厂 vendor_boot 的 dtb 区> <我们的 dtb> <输出 blob>")
    stock_blob, our_dtb, out_blob = sys.argv[1:]
    fdtget, fdtput = shutil.which('fdtget'), shutil.which('fdtput')
    if not fdtget or not fdtput:
        sys.exit('错误：需要 fdtget/fdtput（device-tree-compiler）')
    data = open(stock_blob, 'rb').read()
    our = open(our_dtb, 'rb').read()
    out = bytearray(); off = 0; replaced = 0; idx = 0

    def get_u(path, prop):
        p = subprocess.run([fdtget, '-t', 'u', path, '/', prop],
                           capture_output=True, text=True)
        if p.returncode != 0:
            return None
        return [int(x) for x in p.stdout.split()]

    with tempfile.TemporaryDirectory() as td:
        while off < len(data):
            if off + 8 > len(data):
                sys.exit('错误：原厂 DTB 区尾部截断')
            magic, total = struct.unpack_from('>II', data, off)
            if magic != 0xd00dfeed or total < 40 or off + total > len(data):
                sys.exit(f'错误：offset {off} 不是有效 FDT')
            f = os.path.join(td, f'fdt{idx}.dtb')
            open(f, 'wb').write(data[off:off + total])
            msm = get_u(f, 'qcom,msm-id')
            if msm and 0x22d in msm:
                board = get_u(f, 'qcom,board-id') or [0, 0]
                g = os.path.join(td, f'ours{idx}.dtb')
                open(g, 'wb').write(our)
                # fdtput -t u takes each 32-bit cell as a separate decimal arg.
                subprocess.run([fdtput, '-t', 'u', g, '/', 'qcom,msm-id', *map(str, msm)], check=True)
                subprocess.run([fdtput, '-t', 'u', g, '/', 'qcom,board-id', *map(str, board)], check=True)
                # sanity: our DTB must expose the same ad-hoc overlay symbol table
                chk = subprocess.run([fdtget, '-l', g, '/'], capture_output=True, text=True)
                if chk.returncode != 0 or '__symbols__' not in chk.stdout.split():
                    sys.exit(f'错误：我们的 DTB 没有 __symbols__（fdt {idx}）')
                out += open(g, 'rb').read()
                replaced += 1
                print(f'replace fdt{idx}: stock msm={msm} board={board} -> our DTB', file=sys.stderr)
            else:
                out += data[off:off + total]
            off += total; idx += 1
    if not replaced:
        sys.exit('错误：原厂 vendor_boot dtb 区里没找到 msm-id 0x22d 的 FDT')
    open(out_blob, 'wb').write(out)
    print(f'wrote {out_blob}: {len(data)} -> {len(out)} bytes, {idx} FDTs, replaced {replaced}', file=sys.stderr)

if __name__ == '__main__':
    main()
