// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright Contributors to the U-Boot project.

#define LOG_CATEGORY UCLASS_CLK

#include <clk-uclass.h>
#include <dm.h>
#include <asm/arch-rockchip/clock.h>
#include <asm/arch-rockchip/cru_rv1126b.h>
#include <asm/arch-rockchip/hardware.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dt-bindings/clock/rockchip,rv1126b-cru.h>

#define DIV_TO_RATE(input_rate, div)	((input_rate) / ((div) + 1))

static struct rockchip_pll_rate_table rv1126b_pll_rates[] = {
	/* _mhz, _refdiv, _fbdiv, _postdiv1, _postdiv2, _dsmpd, _frac */
	RK3036_PLL_RATE(1200000000, 1, 100, 2, 1, 1, 0),
	RK3036_PLL_RATE(1188000000, 1, 99, 2, 1, 1, 0),
	RK3036_PLL_RATE(1000000000, 3, 250, 2, 1, 1, 0),
	{ /* sentinel */ },
};

static struct rockchip_pll_clock rv1126b_pll_clks[] = {
	[GPLL] = PLL(pll_rk3328, PLL_GPLL, RV1126B_PLL_CON(8),
		     RV1126B_MODE_CON, 2, 10, 0, rv1126b_pll_rates),
	[AUPLL] = PLL(pll_rk3328, PLL_AUPLL, RV1126B_PLL_CON(0),
		      RV1126B_MODE_CON, 0, 10, 0, rv1126b_pll_rates),
	[CPLL] = PLL(pll_rk3328, PLL_CPLL, RV1126B_PERIPLL_CON(0),
		     RV1126B_MODE_CON, 4, 10, 0, rv1126b_pll_rates),
};

static ulong rv1126b_parent_rate(struct rv1126b_clk_priv *priv, u32 sel)
{
	switch (sel) {
	case CLK_SEL_GPLL:
		return priv->gpll_hz;
	case CLK_SEL_CPLL:
		return priv->cpll_hz;
	default:
		return OSC_HZ;
	}
}

/* Pick the parent which gets the closest to the rate, without exceeding it */
static u32 rv1126b_parent_select(struct rv1126b_clk_priv *priv, ulong rate)
{
	if (OSC_HZ % rate == 0)
		return CLK_SEL_24M;
	if (priv->cpll_hz % rate == 0)
		return CLK_SEL_CPLL;

	return CLK_SEL_GPLL;
}

static ulong rv1126b_mmc_con(ulong id)
{
	switch (id) {
	case HCLK_SDMMC0:
	case CCLK_SDMMC0:
		return RV1126B_CLKSEL_CON(45);
	case HCLK_SDMMC1:
	case CCLK_SDMMC1:
		return RV1126B_CLKSEL_CON(46);
	default:
		return RV1126B_CLKSEL_CON(47);
	}
}

/* The MMC controllers divide their input clock by two */
static ulong rv1126b_mmc_get_rate(struct rv1126b_clk_priv *priv, ulong id)
{
	u32 con = readl(rv1126b_mmc_con(id));
	ulong prate;

	prate = rv1126b_parent_rate(priv, FIELD_GET(CCLK_MMC_SEL_MASK, con));

	return DIV_TO_RATE(prate, FIELD_GET(CCLK_MMC_DIV_MASK, con)) / 2;
}

static ulong rv1126b_mmc_set_rate(struct rv1126b_clk_priv *priv, ulong id,
				  ulong rate)
{
	u32 sel, div;

	rate *= 2;
	sel = rv1126b_parent_select(priv, rate);
	div = DIV_ROUND_UP(rv1126b_parent_rate(priv, sel), rate);
	div = min_t(u32, div, FIELD_MAX(CCLK_MMC_DIV_MASK) + 1);

	rk_clrsetreg(rv1126b_mmc_con(id), CCLK_MMC_SEL_MASK | CCLK_MMC_DIV_MASK,
		     FIELD_PREP(CCLK_MMC_SEL_MASK, sel) |
		     FIELD_PREP(CCLK_MMC_DIV_MASK, div - 1));

	return rv1126b_mmc_get_rate(priv, id);
}

static ulong rv1126b_saradc_get_rate(struct rv1126b_clk_priv *priv)
{
	u32 con = readl(RV1126B_CLKSEL_CON(63));
	ulong prate;

	prate = con & CLK_SARADC0_SEL_MASK ? OSC_HZ : priv->gpll_hz / 6;

	return DIV_TO_RATE(prate, FIELD_GET(CLK_SARADC0_DIV_MASK, con));
}

static ulong rv1126b_saradc_set_rate(struct rv1126b_clk_priv *priv, ulong rate)
{
	u32 div = clamp_t(u32, DIV_ROUND_UP(OSC_HZ, rate), 1,
			  FIELD_MAX(CLK_SARADC0_DIV_MASK) + 1);

	rk_clrsetreg(RV1126B_CLKSEL_CON(63),
		     CLK_SARADC0_SEL_MASK | CLK_SARADC0_DIV_MASK,
		     CLK_SARADC0_SEL_MASK |
		     FIELD_PREP(CLK_SARADC0_DIV_MASK, div - 1));

	return rv1126b_saradc_get_rate(priv);
}

static ulong rv1126b_mac_out2io_get_rate(struct rv1126b_clk_priv *priv)
{
	u32 con = readl(RV1126B_CLKSEL_CON(69));
	ulong prate;

	prate = rv1126b_parent_rate(priv,
				    FIELD_GET(CLK_MAC_OUT2IO_SEL_MASK, con));

	return DIV_TO_RATE(prate, FIELD_GET(CLK_MAC_OUT2IO_DIV_MASK, con));
}

static ulong rv1126b_mac_out2io_set_rate(struct rv1126b_clk_priv *priv,
					 ulong rate)
{
	u32 sel = rv1126b_parent_select(priv, rate);
	u32 div = DIV_ROUND_UP(rv1126b_parent_rate(priv, sel), rate);

	div = min_t(u32, div, FIELD_MAX(CLK_MAC_OUT2IO_DIV_MASK) + 1);

	rk_clrsetreg(RV1126B_CLKSEL_CON(69),
		     CLK_MAC_OUT2IO_SEL_MASK | CLK_MAC_OUT2IO_DIV_MASK,
		     FIELD_PREP(CLK_MAC_OUT2IO_SEL_MASK, sel) |
		     FIELD_PREP(CLK_MAC_OUT2IO_DIV_MASK, div - 1));

	/* There is no enable operation, so ungate the output here */
	rk_clrreg(RV1126B_CLKGATE_CON(15), CLK_MAC_OUT2IO_GATE);

	return rv1126b_mac_out2io_get_rate(priv);
}

static ulong rv1126b_gmac_ptp_get_rate(struct rv1126b_clk_priv *priv)
{
	u32 con = readl(RV1126B_CLKSEL_CON(45));
	ulong prate;

	prate = con & CLK_GMAC_PTP_REF_SEL_MASK ? OSC_HZ : priv->cpll_hz;

	return DIV_TO_RATE(prate, FIELD_GET(CLK_GMAC_PTP_REF_DIV_MASK, con));
}

static ulong rv1126b_wdt_get_rate(struct rv1126b_clk_priv *priv)
{
	u32 con = readl(RV1126B_CLKSEL_CON(46));

	/* The other parent is clk_cpll_div10, set up by rv1126b_clk_init_xpl */
	return con & TCLK_WDT_NS_SEL_MASK ? OSC_HZ : priv->gpll_hz / 12;
}

static ulong rv1126b_clk_get_rate(struct clk *clk)
{
	struct rv1126b_clk_priv *priv = dev_get_priv(clk->dev);

	switch (clk->id) {
	case PLL_GPLL:
		return priv->gpll_hz;
	case PLL_AUPLL:
		return priv->aupll_hz;
	case PLL_CPLL:
		return priv->cpll_hz;
	case HCLK_SDMMC0:
	case CCLK_SDMMC0:
	case HCLK_SDMMC1:
	case CCLK_SDMMC1:
	case HCLK_EMMC:
	case CCLK_EMMC:
		return rv1126b_mmc_get_rate(priv, clk->id);
	case CLK_SARADC0:
	case CLK_SARADC0_SRC:
		return rv1126b_saradc_get_rate(priv);
	case CLK_MAC_OUT2IO:
		return rv1126b_mac_out2io_get_rate(priv);
	case CLK_GMAC_125M:
		return priv->cpll_hz / 8;
	case CLK_50M_GMAC_IOBUF_VI:
		return priv->cpll_hz / 20;
	case CLK_GMAC_PTP_REF:
	case CLK_GMAC_PTP_REF_SRC:
		return rv1126b_gmac_ptp_get_rate(priv);
	case TCLK_WDT_NS:
	case TCLK_WDT_NS_SRC:
		return rv1126b_wdt_get_rate(priv);
	case CLK_REF_USB3OTG:
	case CLK_SUSPEND_USB3OTG:
		return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rv1126b_pll_set_rate(struct rv1126b_clk_priv *priv,
				  enum rv1126b_pll_id id, ulong *hz, ulong rate)
{
	int ret;

	if (*hz == rate)
		return rate;

	ret = rockchip_pll_set_rate(&rv1126b_pll_clks[id], priv->cru, id, rate);
	if (ret)
		return ret;

	*hz = rockchip_pll_get_rate(&rv1126b_pll_clks[id], priv->cru, id);

	return *hz;
}

static ulong rv1126b_clk_set_rate(struct clk *clk, ulong rate)
{
	struct rv1126b_clk_priv *priv = dev_get_priv(clk->dev);

	if (!rate)
		return -EINVAL;

	switch (clk->id) {
	case PLL_GPLL:
		return rv1126b_pll_set_rate(priv, GPLL, &priv->gpll_hz, rate);
	case PLL_CPLL:
		return rv1126b_pll_set_rate(priv, CPLL, &priv->cpll_hz, rate);
	case HCLK_SDMMC0:
	case CCLK_SDMMC0:
	case HCLK_SDMMC1:
	case CCLK_SDMMC1:
	case HCLK_EMMC:
	case CCLK_EMMC:
		return rv1126b_mmc_set_rate(priv, clk->id, rate);
	case CLK_SARADC0:
	case CLK_SARADC0_SRC:
		return rv1126b_saradc_set_rate(priv, rate);
	case CLK_MAC_OUT2IO:
		return rv1126b_mac_out2io_set_rate(priv, rate);
	default:
		return -ENOENT;
	}
}

static struct clk_ops rv1126b_clk_ops = {
	.get_rate = rv1126b_clk_get_rate,
	.set_rate = rv1126b_clk_set_rate,
};

/*
 * The boot ROM leaves its own settings behind. Set the dividers for GPLL at
 * full speed first, only then speed it up.
 */
static void rv1126b_clk_init_xpl(void)
{
	/* 594 MHz for the CPU */
	rk_clrsetreg(RV1126B_CLKSEL_CON(60), CLK_CORE_PLL_DIV_MASK,
		     FIELD_PREP(CLK_CORE_PLL_DIV_MASK, 1));

	/* 198 MHz for the 200 MHz buses */
	rk_clrsetreg(RV1126B_CLKSEL_CON(2), CLK_GPLL_DIV6_DIV_MASK,
		     FIELD_PREP(CLK_GPLL_DIV6_DIV_MASK, 5));

	/* 99 MHz for the 100 MHz ones, by way of clk_aisp_pll_src */
	rk_clrsetreg(RV1126B_CLKSEL_CON(1),
		     CLK_CPLL_DIV10_SEL_MASK | CLK_CPLL_DIV10_DIV_MASK,
		     CLK_CPLL_DIV10_SEL_MASK |
		     FIELD_PREP(CLK_CPLL_DIV10_DIV_MASK, 11));
}

static int rv1126b_clk_probe(struct udevice *dev)
{
	struct rv1126b_clk_priv *priv = dev_get_priv(dev);
	ulong rate;

	priv->cru = (void *)RV1126B_CRU_BASE;

	priv->gpll_hz = rockchip_pll_get_rate(&rv1126b_pll_clks[GPLL],
					      priv->cru, GPLL);
	priv->aupll_hz = rockchip_pll_get_rate(&rv1126b_pll_clks[AUPLL],
					       priv->cru, AUPLL);
	priv->cpll_hz = rockchip_pll_get_rate(&rv1126b_pll_clks[CPLL],
					      priv->cru, CPLL);

	if (!IS_ENABLED(CONFIG_XPL_BUILD))
		return 0;

	rate = rv1126b_pll_set_rate(priv, GPLL, &priv->gpll_hz, 1188 * MHz);
	if (IS_ERR_VALUE(rate))
		log_err("cannot set the rate of GPLL: %ld\n", rate);

	rate = rv1126b_pll_set_rate(priv, CPLL, &priv->cpll_hz, 1000 * MHz);
	if (IS_ERR_VALUE(rate))
		log_err("cannot set the rate of CPLL: %ld\n", rate);

	return 0;
}

static int rv1126b_clk_bind(struct udevice *dev)
{
	struct udevice *sys_child;
	struct sysreset_reg *priv;
	int ret;

	if (IS_ENABLED(CONFIG_XPL_BUILD))
		rv1126b_clk_init_xpl();

	/* The reset driver does not have a device node, so bind it here */
	ret = device_bind_driver(dev, "rockchip_sysreset", "sysreset",
				 &sys_child);
	if (ret) {
		log_debug("Warning: No sysreset driver: ret=%d\n", ret);
	} else {
		priv = malloc(sizeof(struct sysreset_reg));
		priv->glb_srst_fst_value = RV1126B_GLB_SRST_FST;
		priv->glb_srst_snd_value = RV1126B_GLB_SRST_SND;
		dev_set_priv(sys_child, priv);
	}

	if (!CONFIG_IS_ENABLED(RESET_ROCKCHIP))
		return 0;

	ret = rv1126b_reset_bind_lut(dev, RV1126B_SOFTRST_CON0,
				     RV1126B_SOFTRST_NUM);
	if (ret)
		log_debug("Warning: software reset driver bind failed\n");

	return 0;
}

static const struct udevice_id rv1126b_clk_ids[] = {
	{ .compatible = "rockchip,rv1126b-cru" },
	{ }
};

U_BOOT_DRIVER(rockchip_rv1126b_cru) = {
	.name		= "rockchip_rv1126b_cru",
	.id		= UCLASS_CLK,
	.of_match	= rv1126b_clk_ids,
	.priv_auto	= sizeof(struct rv1126b_clk_priv),
	.ops		= &rv1126b_clk_ops,
	.bind		= rv1126b_clk_bind,
	.probe		= rv1126b_clk_probe,
};
