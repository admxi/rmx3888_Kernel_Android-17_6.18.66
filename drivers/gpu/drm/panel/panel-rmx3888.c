// SPDX-License-Identifier: GPL-2.0-only
/*
 * RMX3888 (Realme GT5 Pro) AMOLED panel — 6.18 移植骨架
 *
 * 面板规格（来自设备 displayConfiguration）：
 *   - 1264 x 2780，500 dpi，约 6.78"
 *   - 4-lane DSI，LTPO AMOLED
 *
 * 注意：这个驱动目前只包含 DSI 时序与电源/背光控制，
 * DDIC 初始化序列（DCS 命令表）尚需从 OPPO vendor 源码或
 * vendor_boot 里的 display 模块提取后补入 rmx3888_init_seq[]。
 * 在没有该序列之前，probe 会成功、DSI 能链路训练，但面板不会点亮。
 *
 * 后续接入 QTI msm_drm 的 DSI 控制器（drivers/gpu/drm/msm）后即可工作。
 */

#include <linux/backlight.h>
#include <linux/delay.h>
#include <linux/gpio/consumer.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/regulator/consumer.h>

#include <drm/drm_mipi_dsi.h>
#include <drm/drm_modes.h>
#include <drm/drm_panel.h>

#include <video/mipi_display.h>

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

/*
 * TODO(port): DDIC 初始化序列。
 * 需要从 OPPO 的 panel 驱动（vendor_boot 中 msm_drm 模块 / OPPO 6.1 源码）
 * 提取，通常包含数十条 DCS 写入（0xB0/0xF0 页切换、Gamma、VCOM、
 * LTPO 刷新率切换、ESD 配置等）。填入后即可点亮。
 */
static const struct mipi_dsi_msg rmx3888_init_seq[] __maybe_unused = {
	/* 占位：等待 DDIC 序列 */
};

static int rmx3888_panel_prepare(struct drm_panel *panel)
{
	struct rmx3888_panel *ctx = to_rmx3888_panel(panel);
	int ret;

	if (ctx->prepared)
		return 0;

	ret = regulator_bulk_enable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	if (ret < 0)
		return ret;

	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	usleep_range(10000, 11000);
	gpiod_set_value_cansleep(ctx->reset_gpio, 1);
	usleep_range(10000, 11000);

	ctx->prepared = true;
	return 0;
}

static int rmx3888_panel_unprepare(struct drm_panel *panel)
{
	struct rmx3888_panel *ctx = to_rmx3888_panel(panel);

	if (!ctx->prepared)
		return 0;

	gpiod_set_value_cansleep(ctx->reset_gpio, 0);
	regulator_bulk_disable(ARRAY_SIZE(ctx->supplies), ctx->supplies);
	ctx->prepared = false;
	return 0;
}

static int rmx3888_panel_get_modes(struct drm_panel *panel,
				   struct drm_connector *connector)
{
	struct drm_display_mode *mode;

	mode = drm_mode_duplicate(connector->dev, &(struct drm_display_mode){
		.clock = 315000, /* kHz, TODO: 按实际 DSC/刷新率校准 */
		.hdisplay = 1264,
		.hsync_start = 1264 + 16,
		.hsync_end = 1264 + 16 + 16,
		.htotal = 1264 + 16 + 16 + 16,
		.vdisplay = 2780,
		.vsync_start = 2780 + 8,
		.vsync_end = 2780 + 8 + 4,
		.vtotal = 2780 + 8 + 4 + 8,
		.type = DRM_MODE_TYPE_DRIVER | DRM_MODE_TYPE_PREFERRED,
	});
	if (!mode)
		return -ENOMEM;

	drm_mode_set_name(mode);
	drm_mode_probed_add(connector, mode);
	return 1;
}

static const struct drm_panel_funcs rmx3888_panel_funcs = {
	.prepare = rmx3888_panel_prepare,
	.unprepare = rmx3888_panel_unprepare,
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
	ctx->supplies[1].supply = "vci";	/* 3.2V (L13B) */
	ctx->supplies[2].supply = "vdd";	/* 1.2V */

	ret = devm_regulator_bulk_get(&dsi->dev, ARRAY_SIZE(ctx->supplies),
				      ctx->supplies);
	if (ret < 0)
		return dev_err_probe(&dsi->dev, ret, "failed to get regulators\n");

	ctx->reset_gpio = devm_gpiod_get(&dsi->dev, "reset", GPIOD_OUT_LOW);
	if (IS_ERR(ctx->reset_gpio))
		return dev_err_probe(&dsi->dev, PTR_ERR(ctx->reset_gpio),
				     "failed to get reset gpio\n");

	ctx->dsi = dsi;
	mipi_dsi_set_drvdata(dsi, ctx);

	drm_panel_init(&ctx->panel, &dsi->dev, &rmx3888_panel_funcs,
		       DRM_MODE_CONNECTOR_DSI);
	drm_panel_add(&ctx->panel);

	dsi->lanes = 4;
	dsi->format = MIPI_DSI_FMT_RGB888;
	dsi->mode_flags = MIPI_DSI_MODE_VIDEO | MIPI_DSI_MODE_VIDEO_BURST |
			  MIPI_DSI_MODE_NO_EOT_PACKET;

	ret = mipi_dsi_attach(dsi);
	if (ret < 0) {
		drm_panel_remove(&ctx->panel);
		return ret;
	}

	dev_info(&dsi->dev, "RMX3888 panel 1264x2780 attached (DDIC init seq pending)\n");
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
MODULE_DESCRIPTION("RMX3888 1264x2780 AMOLED panel (skeleton)");
MODULE_LICENSE("GPL");
