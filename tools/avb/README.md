`avbtool.py` 来源：AOSP `external/avb/avbtool.py`（通过 LineageOS/android_external_avb
lineage-24.0 镜像取得，版本 1.4.0，Apache-2.0；文件头保留原始许可）。
用于给 boot/vendor_boot 生成与 AOSP AVB 兼容的 footer/vbmeta。
仅用于本机移植打包；测试密钥可用 `openssl genrsa 4096` 生成，解锁 bootloader 才接受自签镜像。
