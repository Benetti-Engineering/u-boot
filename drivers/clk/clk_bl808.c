// SPDX-License-Identifier: GPL-2.0+
/*
 * Bouffalo Lab BL808 clock driver
 *
 * The PLLs and the parents of all clocks are set up by SPL, here the leaf
 * clocks are only enabled and their rate is worked out.
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <clk-uclass.h>
#include <dm.h>
#include <asm/io.h>
#include <dt-bindings/clock/bflb,bl808-clk.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/err.h>

#define GLB_SDH_CFG0			0x430
#define  GLB_SDH_CLK_EN			BIT(13)
#define  GLB_SDH_CLK_SEL_CPUPLL		BIT(12)
#define  GLB_SDH_CLK_DIV		GENMASK(11, 9)
#define GLB_CGEN_CFG2			0x588
#define  GLB_CGEN_SDH			BIT(22)

#define MM_GLB_CLK_CTRL_CPU		0x00
#define  MM_GLB_XCLK_SEL_XTAL		BIT(10)
#define  MM_GLB_UART_CLK_SEL		GENMASK(5, 4)
#define   MM_GLB_UART_CLK_SEL_160M	1
#define   MM_GLB_UART_CLK_SEL_XCLK	2
#define MM_GLB_CLK_CTRL_PERI		0x10
#define  MM_GLB_UART0_CLK_DIV		GENMASK(19, 17)
#define  MM_GLB_UART0_CLK_EN		BIT(16)

#define XTAL_RATE			40000000
#define RC32M_RATE			32000000
#define WIFIPLL_RATE			960000000
#define WIFIPLL_DIV10_RATE		(WIFIPLL_RATE / 10)
#define CPUPLL_DIV4_RATE		100000000

struct bl808_clk_priv {
	void __iomem *base;
};

static ulong bl808_glb_get_rate(struct clk *clk)
{
	struct bl808_clk_priv *priv = dev_get_priv(clk->dev);
	ulong rate;
	u32 val;

	switch (clk->id) {
	case CLK_GLB_WIFIPLL:
		return WIFIPLL_RATE;
	case CLK_GLB_WIFIPLL_DIV10:
		return WIFIPLL_DIV10_RATE;
	case CLK_GLB_SDH:
		val = readl(priv->base + GLB_SDH_CFG0);
		rate = val & GLB_SDH_CLK_SEL_CPUPLL ? CPUPLL_DIV4_RATE :
						      WIFIPLL_DIV10_RATE;
		return rate / (FIELD_GET(GLB_SDH_CLK_DIV, val) + 1);
	default:
		return -ENOENT;
	}
}

static int bl808_glb_enable(struct clk *clk)
{
	struct bl808_clk_priv *priv = dev_get_priv(clk->dev);

	switch (clk->id) {
	case CLK_GLB_WIFIPLL:
	case CLK_GLB_WIFIPLL_DIV10:
		return 0;
	case CLK_GLB_SDH:
		/* The source and the divider can't be changed while running */
		clrbits_le32(priv->base + GLB_SDH_CFG0, GLB_SDH_CLK_EN);
		clrbits_le32(priv->base + GLB_SDH_CFG0,
			     GLB_SDH_CLK_SEL_CPUPLL | GLB_SDH_CLK_DIV);
		setbits_le32(priv->base + GLB_SDH_CFG0, GLB_SDH_CLK_EN);
		return 0;
	case CLK_GLB_SDH_AHB:
		setbits_le32(priv->base + GLB_CGEN_CFG2, GLB_CGEN_SDH);
		return 0;
	default:
		return -ENOENT;
	}
}

static const struct clk_ops bl808_glb_clk_ops = {
	.get_rate = bl808_glb_get_rate,
	.enable = bl808_glb_enable,
};

static ulong bl808_mm_glb_get_rate(struct clk *clk)
{
	struct bl808_clk_priv *priv = dev_get_priv(clk->dev);
	u32 ctrl = readl(priv->base + MM_GLB_CLK_CTRL_CPU);
	ulong xclk, uart;

	xclk = ctrl & MM_GLB_XCLK_SEL_XTAL ? XTAL_RATE : RC32M_RATE;

	switch (FIELD_GET(MM_GLB_UART_CLK_SEL, ctrl)) {
	case MM_GLB_UART_CLK_SEL_160M:
		uart = 160000000;
		break;
	case MM_GLB_UART_CLK_SEL_XCLK:
		uart = xclk;
		break;
	default:
		uart = 0;
	}

	switch (clk->id) {
	case CLK_MM_XCLK:
		return xclk;
	case CLK_MM_UART:
		return uart;
	case CLK_MM_UART0:
		return uart / (FIELD_GET(MM_GLB_UART0_CLK_DIV,
			       readl(priv->base + MM_GLB_CLK_CTRL_PERI)) + 1);
	default:
		return -ENOENT;
	}
}

static int bl808_mm_glb_enable(struct clk *clk)
{
	struct bl808_clk_priv *priv = dev_get_priv(clk->dev);

	switch (clk->id) {
	case CLK_MM_XCLK:
	case CLK_MM_UART:
		return 0;
	case CLK_MM_UART0:
		setbits_le32(priv->base + MM_GLB_CLK_CTRL_PERI,
			     MM_GLB_UART0_CLK_EN);
		return 0;
	default:
		return -ENOENT;
	}
}

static const struct clk_ops bl808_mm_glb_clk_ops = {
	.get_rate = bl808_mm_glb_get_rate,
	.enable = bl808_mm_glb_enable,
};

static int bl808_clk_probe(struct udevice *dev)
{
	struct bl808_clk_priv *priv = dev_get_priv(dev);

	priv->base = dev_read_addr_ptr(dev);

	return priv->base ? 0 : -EINVAL;
}

static const struct udevice_id bl808_glb_clk_ids[] = {
	{ .compatible = "bflb,bl808-glb" },
	{ }
};

U_BOOT_DRIVER(bl808_glb_clk) = {
	.name = "bl808_glb_clk",
	.id = UCLASS_CLK,
	.of_match = bl808_glb_clk_ids,
	.priv_auto = sizeof(struct bl808_clk_priv),
	.probe = bl808_clk_probe,
	.ops = &bl808_glb_clk_ops,
};

static const struct udevice_id bl808_mm_glb_clk_ids[] = {
	{ .compatible = "bflb,bl808-mm-glb" },
	{ }
};

U_BOOT_DRIVER(bl808_mm_glb_clk) = {
	.name = "bl808_mm_glb_clk",
	.id = UCLASS_CLK,
	.of_match = bl808_mm_glb_clk_ids,
	.priv_auto = sizeof(struct bl808_clk_priv),
	.probe = bl808_clk_probe,
	.ops = &bl808_mm_glb_clk_ops,
	.flags = DM_FLAG_PRE_RELOC,
};
