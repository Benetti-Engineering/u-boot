// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Minimal clock driver for the HPS clock module of the D-Robotics X5
 *
 * Only the card clocks of the SD/MMC controllers are supported, at the rate
 * which the previous boot stage set.
 */

#include <clk-uclass.h>
#include <dm.h>
#include <asm/io.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/math64.h>

#include <dt-bindings/clock/d-robotics,x5-crm.h>

#define X5_OSC_RATE			24000000

/* CPU PLL, the first one of the module */
#define X5_PLL_CFG			0x0
#define X5_PLL_CFG_PREDIV		GENMASK(10, 6)
#define X5_PLL_FBDIV			0x4
#define X5_PLL_FBDIV_MINT		GENMASK(25, 16)
#define X5_PLL_FBDIV_FRAC		GENMASK(15, 0)
#define X5_PLL_POSTDIV			0x8
#define X5_PLL_POSTDIV_P_DIVVCO		GENMASK(11, 8)
#define X5_PLL_POSTDIV_P_DIV		GENMASK(7, 2)

#define X5_PLL_MINT_OFFSET		16
#define X5_PLL_FRAC_BITS		16

/* Clock generators */
#define X5_HPS_GEN(n)			(0x1000 + (n) * 0x20)
#define X5_GEN_EN			BIT(28)
#define X5_GEN_MUX			GENMASK(26, 24)
#define X5_GEN_MUX_OSC			0
#define X5_GEN_MUX_CPU_PLL_P		1
#define X5_GEN_PREDIV			GENMASK(18, 16)
#define X5_GEN_POSTDIV			GENMASK(5, 0)

struct x5_clk_priv {
	void __iomem *base;
};

static void __iomem *x5_clk_gen(struct clk *clk)
{
	struct x5_clk_priv *priv = dev_get_priv(clk->dev);

	switch (clk->id) {
	case X5_HSIO_EMMC_CCLK:
		return priv->base + X5_HPS_GEN(0x3a);
	case X5_HSIO_SD_CCLK:
		return priv->base + X5_HPS_GEN(0x3c);
	case X5_HSIO_SDIO_CCLK:
		return priv->base + X5_HPS_GEN(0x3e);
	default:
		return NULL;
	}
}

static u32 x5_pll_divvco(u32 val)
{
	switch (val) {
	case 0x0:
		return 2;
	case 0x8:
		return 4;
	case 0xc:
		return 8;
	case 0xd:
		return 16;
	case 0xe:
		return 32;
	case 0xf:
		return 64;
	default:
		return 0;
	}
}

static ulong x5_clk_cpu_pll_p_rate(void __iomem *pll)
{
	u32 cfg = readl(pll + X5_PLL_CFG);
	u32 fbdiv = readl(pll + X5_PLL_FBDIV);
	u32 postdiv = readl(pll + X5_PLL_POSTDIV);
	u32 div = x5_pll_divvco(FIELD_GET(X5_PLL_POSTDIV_P_DIVVCO, postdiv));
	u64 rate;

	if (!div)
		return 0;

	div *= FIELD_GET(X5_PLL_POSTDIV_P_DIV, postdiv) + 1;
	div *= FIELD_GET(X5_PLL_CFG_PREDIV, cfg) + 1;

	rate = (u64)X5_OSC_RATE * FIELD_GET(X5_PLL_FBDIV_FRAC, fbdiv);
	rate >>= X5_PLL_FRAC_BITS;
	rate += (u64)X5_OSC_RATE *
		(FIELD_GET(X5_PLL_FBDIV_MINT, fbdiv) + X5_PLL_MINT_OFFSET);

	return DIV_ROUND_CLOSEST_ULL(rate, div);
}

static ulong x5_clk_get_rate(struct clk *clk)
{
	struct x5_clk_priv *priv = dev_get_priv(clk->dev);
	void __iomem *gen = x5_clk_gen(clk);
	ulong rate;
	u32 val;

	if (!gen)
		return -ENOENT;

	val = readl(gen);

	switch (FIELD_GET(X5_GEN_MUX, val)) {
	case X5_GEN_MUX_OSC:
		rate = X5_OSC_RATE;
		break;
	case X5_GEN_MUX_CPU_PLL_P:
		rate = x5_clk_cpu_pll_p_rate(priv->base);
		break;
	default:
		return -EINVAL;
	}

	return DIV_ROUND_CLOSEST(rate, (FIELD_GET(X5_GEN_PREDIV, val) + 1) *
				       (FIELD_GET(X5_GEN_POSTDIV, val) + 1));
}

static int x5_clk_enable(struct clk *clk)
{
	void __iomem *gen = x5_clk_gen(clk);

	if (!gen)
		return -ENOENT;

	setbits_le32(gen, X5_GEN_EN);

	return 0;
}

static int x5_clk_disable(struct clk *clk)
{
	void __iomem *gen = x5_clk_gen(clk);

	if (!gen)
		return -ENOENT;

	clrbits_le32(gen, X5_GEN_EN);

	return 0;
}

static const struct clk_ops x5_clk_ops = {
	.get_rate = x5_clk_get_rate,
	.enable = x5_clk_enable,
	.disable = x5_clk_disable,
};

static int x5_clk_probe(struct udevice *dev)
{
	struct x5_clk_priv *priv = dev_get_priv(dev);

	priv->base = dev_read_addr_ptr(dev);

	return priv->base ? 0 : -EINVAL;
}

static const struct udevice_id x5_clk_ids[] = {
	{ .compatible = "d-robotics,x5-hps-crm" },
	{ /* sentinel */ }
};

U_BOOT_DRIVER(x5_clk) = {
	.name		= "x5_clk",
	.id		= UCLASS_CLK,
	.of_match	= x5_clk_ids,
	.probe		= x5_clk_probe,
	.priv_auto	= sizeof(struct x5_clk_priv),
	.ops		= &x5_clk_ops,
};
