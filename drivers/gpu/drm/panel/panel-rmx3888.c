// SPDX-License-Identifier: GPL-2.0-only
/*
 * RMX3888 (Realme GT5 Pro) AMOLED panel: BOE ILI7838E, 1264x2780, DSC cmd mode
 *
 * 面板配置与 DCS 初始化序列提取自设备 dtbo.img 中的
 * qcom,mdss_dsi_panel_enzo_boe_ili7838e_1264_2780_dsc_cmd 节点，
 * 由 QTI msm_drm 的 qcom,mdss-dsi-* 绑定翻译为上游 DRM panel 驱动。
 *
 * 关键参数：
 *   - 1264 x 2780，144 Hz（dtbo 另有 120 Hz 模式）
 *   - 4-lane DSI，command mode
 *   - DSC: 8 bpp / 10 bpc，slice 632x20，2 个编码器，DSC 1.2
 *   - porch: hfp 26 / hbp 26 / hpw 2，vfp 42 / vbp 58 / vpw 2
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/display/drm_dsc.h>
#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#include <video/mipi_display.h>

#define RMX3888_WIDTH		1264
#define RMX3888_HEIGHT		2780
#define RMX3888_HFP		26
#define RMX3888_HBP		26
#define RMX3888_HPW		2
#define RMX3888_VFP		42
#define RMX3888_VBP		58
#define RMX3888_VPW		2
/* 1318 * 2882 * 144 Hz ≈ 547 MHz */
#define RMX3888_PIXEL_CLOCK	547000

struct rmx3888_dcs_cmd {
	u8 dtype;
	u8 wait;
	u16 delay_ms;
	u8 len;
	u8 data[128];
};

/* 101 条初始化命令，提取自设备 dtbo */
static const struct rmx3888_dcs_cmd rmx3888_on_cmds[] = {
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0x35, 0x00 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0x53, 0x20 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x06 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xc6, 0x01 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x08 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 9, .data = { 0xed, 0xff, 0xff, 0xff, 0xf7, 0xff, 0xff, 0xbf, 0xff } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 9, .data = { 0xee, 0xfe, 0xef, 0xc1, 0xe0, 0x00, 0xc0, 0x01, 0x00 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xd2, 0x03 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x02 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xf8, 0x01 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x20 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xb3, 0x50 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xb5, 0x03 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x08 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xc8, 0x62 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x05 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0x80, 0x19 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 10, .data = { 0xd0, 0xff, 0xaf, 0x56, 0x3d, 0x2d, 0x2d, 0x2d, 0x2d, 0xff } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x20 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xf5, 0x2f } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xf6, 0xc9 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xf7, 0x62 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x22 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 8, .data = { 0xd0, 0x00, 0xda, 0x11, 0x10, 0x32, 0x14, 0x14 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 8, .data = { 0xd3, 0x00, 0xda, 0x11, 0x10, 0x32, 0x14, 0x14 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 8, .data = { 0xd6, 0x00, 0xda, 0x11, 0x10, 0x32, 0x14, 0x14 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 8, .data = { 0xd9, 0x00, 0xda, 0x11, 0x10, 0x32, 0x14, 0x14 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 10, .data = { 0xdc, 0x84, 0x94, 0xbb, 0x00, 0x20, 0xc4, 0xa1, 0xcc, 0x10 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xdd, 0x01 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xde, 0xf1 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xdf, 0x80 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 9, .data = { 0xe0, 0x02, 0x00, 0x5f, 0x21, 0x00, 0x3c, 0x28, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x07 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0x8a, 0x01 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 3, .data = { 0x8b, 0x11, 0xe0 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 100, .data = { 0x81, 0x00, 0x00, 0x00, 0x00, 0x00, 0x12, 0x00, 0x00, 0xab, 0x30, 0x80, 0x0a, 0xdc, 0x04, 0xf0, 0x00, 0x14, 0x02, 0x78, 0x02, 0x78, 0x02, 0x00, 0x02, 0x57, 0x00, 0x20, 0x01, 0xf8, 0x00, 0x08, 0x00, 0x0d, 0x05, 0x7a, 0x04, 0x4f, 0x18, 0x00, 0x10, 0xe0, 0x07, 0x10, 0x20, 0x00, 0x06, 0x0f, 0x0f, 0x33, 0x0e, 0x1c, 0x2a, 0x38, 0x46, 0x54, 0x62, 0x69, 0x70, 0x77, 0x79, 0x7b, 0x7d, 0x7e, 0x02, 0x02, 0x22, 0x00, 0x2a, 0x40, 0x2a, 0xbe, 0x3a, 0xfc, 0x3a, 0xfa, 0x3a, 0xf8, 0x3b, 0x38, 0x3b, 0x78, 0x3b, 0xb6, 0x4b, 0xb6, 0x4b, 0xf4, 0x4b, 0xf4, 0x6c, 0x34, 0x84, 0x74, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x1f } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 3, .data = { 0x83, 0xdb, 0x7f } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 3, .data = { 0x84, 0x2d, 0x7f } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0x85, 0x5f, 0x79, 0x07 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x08 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xd2, 0x05 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0xd3, 0x01 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x01 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x84, 0x43, 0x10, 0x25, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x85, 0x43, 0x10, 0x23, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x86, 0x41, 0x00, 0x24, 0x1e, 0x3b, 0x44, 0x50, 0x00, 0x00, 0x3e, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x87, 0x41, 0x00, 0x25, 0x22, 0x2d, 0x44, 0x50, 0x00, 0x00, 0x3e, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x88, 0x43, 0x10, 0x23, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x89, 0x43, 0x10, 0x25, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x8a, 0x43, 0x10, 0x23, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x8b, 0x43, 0x10, 0x25, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x8c, 0x43, 0x10, 0x25, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 12, .data = { 0x8d, 0x43, 0x10, 0x23, 0x18, 0x55, 0x66, 0x50, 0x00, 0x00, 0x3d, 0xfc } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x09 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 11, .data = { 0x98, 0x26, 0x24, 0x25, 0x26, 0x24, 0x26, 0x24, 0x26, 0x26, 0x24 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x0a } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x84, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x85, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x86, 0x1e, 0x3e, 0x44, 0x25, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x87, 0x1e, 0x36, 0x44, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x88, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x89, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x8a, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x8b, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x8c, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x8d, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x92, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x93, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x94, 0x1e, 0x3e, 0x44, 0x25, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x95, 0x1e, 0x36, 0x44, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x96, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x97, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x98, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x99, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x9a, 0x18, 0x55, 0x66, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0x9b, 0x18, 0x55, 0x66, 0x24, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa0, 0x40, 0x40, 0x66, 0x26, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa1, 0x40, 0x40, 0x66, 0x24, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa2, 0x5a, 0xf3, 0x44, 0x25, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa3, 0x5a, 0xe6, 0x44, 0x26, 0x42 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa4, 0x40, 0x40, 0x66, 0x24, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa5, 0x40, 0x40, 0x66, 0x26, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa6, 0x40, 0x40, 0x66, 0x24, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa7, 0x40, 0x40, 0x66, 0x26, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa8, 0x40, 0x40, 0x66, 0x26, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 6, .data = { 0xa9, 0x40, 0x40, 0x66, 0x24, 0x40 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x05, .wait = 0x00, .delay_ms = 120, .len = 1, .data = { 0x11 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x2d } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0x81, 0x00 } },
	{ .dtype = 0x15, .wait = 0x40, .delay_ms = 0, .len = 2, .data = { 0x85, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x15, .wait = 0x00, .delay_ms = 0, .len = 2, .data = { 0x35, 0x00 } },
	{ .dtype = 0x39, .wait = 0x40, .delay_ms = 0, .len = 4, .data = { 0xff, 0x08, 0x38, 0x00 } },
	{ .dtype = 0x05, .wait = 0x00, .delay_ms = 0, .len = 1, .data = { 0x29 } },
};

/* 关屏：display off (0x28) + sleep in (0x10) */
static const struct rmx3888_dcs_cmd rmx3888_off_cmds[] = {
	{ .dtype = 0x05, .len = 1, .data = { 0x28 } },
	{ .dtype = 0x05, .delay_ms = 120, .len = 1, .data = { 0x10 } },
};


/*
 * DSC 配置（对应 dtbo 的 qcom,mdss-dsc-* 参数）。
 * 其余 RC 参数由 msm DSI 的 dsi_populate_dsc_params() 自动计算。
 */
static struct drm_dsc_config rmx3888_dsc = {
	.bits_per_pixel		= 8,
	.bits_per_component	= 10,
	.slice_width		= 632,
	.slice_height		= 20,
	.dsc_version_major	= 1,
	.dsc_version_minor	= 2,
	.block_pred_enable	= 1,
};

struct rmx3888_panel {
	struct drm_panel panel;
	struct mipi_dsi_device *dsi;
	struct regulator_bulk_data supplies[3];
	struct gpio_desc *reset_gpio;
	bool prepared;
};

static inline struct rmx3888_panel *to_rmx3888_panel(struct drm_panel *panel)
{
	return container_of(panel, struct rmx3888_panel, panel);
}

static int rmx3888_send_seq(struct mipi_dsi_device *dsi,
			    const struct rmx3888_dcs_cmd *cmds, size_t n)
{
	size_t i;
	int ret;

	for (i = 0; i < n; i++) {
		const struct rmx3888_dcs_cmd *c = &cmds[i];

		switch (c->dtype) {
		case MIPI_DSI_DCS_SHORT_WRITE:
			ret = mipi_dsi_dcs_write(dsi, c->data[0], NULL, 0);
			break;
		case MIPI_DSI_DCS_SHORT_WRITE_PARAM:
			ret = mipi_dsi_dcs_write(dsi, c->data[0], &c->data[1],
						 c->len - 1);
			break;
		case MIPI_DSI_DCS_LONG_WRITE:
			ret = mipi_dsi_dcs_write_buffer(dsi, c->data, c->len);
			break;
		default:
			ret = mipi_dsi_generic_write(dsi, c->data, c->len);
			break;
		}
		if (ret < 0) {
			dev_err(&dsi->dev, "cmd 0x%02x failed: %d\n",
				c->data[0], ret);
			return ret;
		}
		if (c->delay_ms)
			msleep(c->delay_ms);
	}
	return 0;
}

static int rmx3888_panel_prepare(struct drm_panel *panel)
{
	struct rmx3888_panel *ctx = to_rmx3888_panel(panel);
	struct mipi_dsi_device *dsi = ctx->dsi;
	int ret;

	if (ctx->prepared)
		return 0;

	ret = regulator_bulk_enable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	if (ret < 0)
		return ret;

	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(15000, 16000);

	ret = rmx3888_send_seq(dsi, rmx3888_on_cmds,
			       ARRAY_SIZE(rmx3888_on_cmds));
	if (ret < 0) {
		dev_err(&dsi->dev, "panel init sequence failed: %d\n", ret);
		goto err_disable;
	}

	ctx->prepared = true;
	return 0;

err_disable:
	regulator_bulk_disable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	return ret;
}

static int rmx3888_panel_unprepare(struct drm_panel *panel)
{
	struct rmx3888_panel *ctx = to_rmx3888_panel(panel);

	if (!ctx->prepared)
		return 0;

	rmx3888_send_seq(ctx->dsi, rmx3888_off_cmds,
			 ARRAY_SIZE(rmx3888_off_cmds));
	regulator_bulk_disable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	ctx->prepared = false;
	return 0;
}

static int rmx3888_panel_enable(struct drm_panel *panel)
{
	struct rmx3888_panel *ctx = to_rmx3888_panel(panel);
	int ret;

	ret = mipi_dsi_dcs_set_display_on(ctx->dsi);
	if (ret < 0)
		return ret;

	/*
	 * 复位后面板默认亮度是 0，不设亮度屏幕就是黑的，首屏内核日志看不到。
	 * 面板是 12-bit 亮度，DCS 0x51 用大端写 0x0fff 拉满；以后接 backlight
	 * 子系统时再改成按用户设置下发。
	 */
	ret = mipi_dsi_dcs_set_display_brightness_large(ctx->dsi, 0x0fff);
	if (ret < 0)
		dev_warn(&ctx->dsi->dev, "set display brightness failed: %d\n",
			 ret);

	return 0;
}

static int rmx3888_panel_disable(struct drm_panel *panel)
{
	return mipi_dsi_dcs_set_display_off(to_rmx3888_panel(panel)->dsi);
}

static int rmx3888_panel_get_modes(struct drm_panel *panel,
				   struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_create(connector->dev);
	if (!mode)
		return -ENOMEM;

	mode->clock = RMX3888_PIXEL_CLOCK;
	mode->hdisplay = RMX3888_WIDTH;
	mode->hsync_start = RMX3888_WIDTH + RMX3888_HFP;
	mode->hsync_end = mode->hsync_start + RMX3888_HPW;
	mode->htotal = mode->hsync_end + RMX3888_HBP;
	mode->vdisplay = RMX3888_HEIGHT;
	mode->vsync_start = RMX3888_HEIGHT + RMX3888_VFP;
	mode->vsync_end = mode->vsync_start + RMX3888_VPW;
	mode->vtotal = mode->vsync_end + RMX3888_VBP;
	mode->type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED;
	drm_mode_set_name(mode);
	drm_mode_probed_add(connector, mode);

	connector->display_info.width_mm = 71;
	connector->display_info.height_mm = 157;
	return 1;
}

static const struct drm_panel_funcs rmx3888_panel_funcs = {
	.prepare = rmx3888_panel_prepare,
	.unprepare = rmx3888_panel_unprepare,
	.enable = rmx3888_panel_enable,
	.disable = rmx3888_panel_disable,
	.get_modes = rmx3888_panel_get_modes,
};

static int rmx3888_panel_probe(struct mipi_dsi_device *dsi)
{
	struct rmx3888_panel *ctx;
	int ret;

	ctx = devm_kzalloc(&dsi->dev, sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;

	ctx->supplies[0].supply = "vddio";	/* 1.8V */
	ctx->supplies[1].supply = "vci";	/* 3.2V (pm8550 L13B) */
	ctx->supplies[2].supply = "vdd";	/* 1.2V */

	ret = devm_regulator_bulk_get(&dsi->dev, ARRAY_SIZE(ctx->supplies),
				      ctx->supplies);
	if (ret < 0)
		return dev_err_probe(&dsi->dev, ret, "regulators\n");

	ctx->reset_gpio = devm_gpiod_get(&dsi->dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(&dsi->dev, PTR_ERR(ctx->reset_gpio),
				     "reset gpio\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	drm_panel_init(&ctx->panel, &dsi->dev, &rmx3888_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);
	drm_panel_add(&ctx->panel);

	/*
	 * DSC: 8bpp / 10bpc，slice 632x20，2 编码器（对应 dtbo 的
	 * qcom,mdss-dsc-* 参数）。DSC 的具体下发由 msm DSI 控制器完成。
	 */
	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->dsc = &rmx3888_dsc;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_NO_EOT_PACKET |
			  MIPI_DSI_CLOCK_NON_CONTINUOUS;

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		return ret;
	}

	dev_info(&dsi->dev,
		 "RMX3888 BOE ILI7838E panel attached: %dx%d@144, DSC 8bpp\n",
		 RMX3888_WIDTH, RMX3888_HEIGHT);
	return 0;
}

static void rmx3888_panel_remove(struct mipi_dsi_device *dsi)
{
	struct rmx3888_panel *ctx = mipi_dsi_get_drvdata(dsi);

	mipi_dsi_detach(dsi);
	drm_panel_remove(&ctx->panel);
}

static const struct of_device_id rmx3888_panel_of_match[] = {
	{ .compatible = "realme,rmx3888-panel" },
	{ /* sentinel */ }
};
MODULE_DEVICE_TABLE(of, rmx3888_panel_of_match);

static struct mipi_dsi_driver rmx3888_panel_driver = {
	.probe = rmx3888_panel_probe,
	.remove = rmx3888_panel_remove,
	.driver = {
		.name = "panel-rmx3888",
		.of_match_table = rmx3888_panel_of_match,
	},
};
module_mipi_dsi_driver(rmx3888_panel_driver);

MODULE_AUTHOR("RMX3888 port");
MODULE_DESCRIPTION("RMX3888 BOE ILI7838E 1264x2780 DSC panel");
MODULE_LICENSE("GPL");
