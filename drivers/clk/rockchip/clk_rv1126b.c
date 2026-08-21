// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2025 Rockchip Electronics Co., Ltd.
 * Author: Elaine Zhang <zhangqing@rock-chips.com>
 */

#define LOG_CATEGORY UCLASS_CLK

#include <clk-uclass.h>
#include <asm/arch-rockchip/clock.h>
#include <asm/arch-rockchip/cru_rv1126b.h>
#include <asm/io.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dt-bindings/clock/rockchip,rv1126b-cru.h>
#include <linux/hw_bitfield.h>

#define RATE_PLL(_clk_id)		rv1126b_pll_get_rate(priv, _clk_id)

#define DIV_TO_RATE(_prate, _div)	((_prate) / ((_div) + 1))
#define DIV_TO_RATE_OSC(_div)		DIV_TO_RATE(OSC_HZ, _div)
#define DIV_TO_RATE_PLL(_clk_id, _div)	DIV_TO_RATE(RATE_PLL(_clk_id), _div)

#define RATE_TO_DIV(_div, _prate, _rate, _mask, _divisible)		\
	(_div = _get_divider(_prate, _rate, _mask, _divisible))
#define RATE_TO_DIV_OSC(_div, _rate, _mask, _divisible)			\
	RATE_TO_DIV(_div, OSC_HZ, _rate, _mask, _divisible)
#define RATE_TO_DIV_PLL(_div, _clk_id, _rate, _mask, _divisible)	\
	RATE_TO_DIV(_div, RATE_PLL(_clk_id), _rate, _mask, _divisible)

static inline u32 _get_divider(ulong prate, ulong rate, u32 mask, bool divisible)
{
	u32 div;

	if (!rate)
		return 0;

	if (divisible && prate % rate)
		return 0;

	div = DIV_ROUND_UP(prate, rate);
	if (!div || ((div - 1) << __ffs(mask)) & ~mask)
		return 0;

	return div;
}

static struct rockchip_pll_rate_table rv1126b_pll_rates[] = {
	/* _mhz, _refdiv, _fbdiv, _postdiv1, _postdiv2, _dsmpd, _frac */
	RK3036_PLL_RATE(1200000000, 1, 100, 2, 1, 1, 0),
	RK3036_PLL_RATE(1188000000, 1, 99, 2, 1, 1, 0),
	RK3036_PLL_RATE(1179648000, 1, 49, 1, 1, 0, 2550137),
	RK3036_PLL_RATE(1000000000, 3, 250, 2, 1, 1, 0),
	RK3036_PLL_RATE(993484800, 1, 41, 1, 1, 0, 6630355),
	RK3036_PLL_RATE(983040000, 1, 40, 1, 1, 0, 16106127),
	RK3036_PLL_RATE(903168000, 1, 75, 2, 1, 0, 4429185),
	RK3036_PLL_RATE(786432000, 2, 131, 2, 1, 0, 1207959),
	{ /* sentinel */ },
};

static struct rockchip_pll_clock rv1126b_pll_clks[] = {
	[AUPLL] = PLL(pll_rk3328, PLL_AUPLL, RV1126B_AUPLL_CON(0),
		      RV1126B_MODE_CON, 0, 10, 0, rv1126b_pll_rates),
	[GPLL] = PLL(pll_rk3328, PLL_GPLL, RV1126B_GPLL_CON(0),
		     RV1126B_MODE_CON, 2, 10, 0, rv1126b_pll_rates),
	[CPLL] = PLL(pll_rk3328, PLL_CPLL, RV1126B_PERI_CPLL_CON(0),
		     RV1126B_MODE_CON, 4, 10, 0, rv1126b_pll_rates),
};

static ulong rv1126b_pll_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	void * const cru_base = (void *)RV1126B_TOPCRU_BASE;
	u32 con, div, sel;

	switch (clk_id) {
	case PLL_AUPLL:
		if (!priv->aupll_hz) {
			priv->aupll_hz = rockchip_pll_get_rate(&rv1126b_pll_clks[AUPLL],
							       cru_base, AUPLL);
			priv->aupll_hz = roundup(priv->aupll_hz, 1000);
		}
		return priv->aupll_hz;
	case PLL_GPLL:
		if (!priv->gpll_hz)
			priv->gpll_hz = rockchip_pll_get_rate(&rv1126b_pll_clks[GPLL],
							      cru_base, GPLL);
		return priv->gpll_hz;
	case PLL_CPLL:
		if (!priv->cpll_hz)
			priv->cpll_hz = rockchip_pll_get_rate(&rv1126b_pll_clks[CPLL],
							      cru_base, CPLL);
		return priv->cpll_hz;
	case CLK_CPLL_DIV20:
		con = readl(RV1126B_CLKSEL_CON(1));
		div = FIELD_GET(CLK_CPLL_DIV20_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_CPLL, div);
	case CLK_CPLL_DIV10:
		con = readl(RV1126B_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_CPLL_DIV10_SEL_MASK, con);
		div = FIELD_GET(CLK_CPLL_DIV10_DIV_MASK, con);
		if (sel == CLK_CPLL_DIV10_SEL_GPLL)
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
		else
			return DIV_TO_RATE_PLL(CLK_AISP_PLL_SRC, div);
	case CLK_CPLL_DIV8:
		con = readl(RV1126B_CLKSEL_CON(1));
		div = FIELD_GET(CLK_CPLL_DIV8_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_CPLL, div);
	case CLK_GPLL_DIV6:
		con = readl(RV1126B_CLKSEL_CON(2));
		div = FIELD_GET(CLK_GPLL_DIV6_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_AISP_PLL_SRC:
		con = readl(RV1126B_CLKSEL_CON(62));
		sel = FIELD_GET(CLK_AISP_PLL_SRC_SEL_MASK, con);
		if (sel == CLK_AISP_PLL_SRC_SEL_AUPLL)
			return RATE_PLL(PLL_AUPLL);
		else if (sel == CLK_AISP_PLL_SRC_SEL_CPLL)
			return RATE_PLL(PLL_CPLL);
		else
			return RATE_PLL(PLL_GPLL);
	default:
		return -ENOENT;
	}
}

static ulong rv1126b_pll_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	void * const cru_base = (void *)RV1126B_TOPCRU_BASE;
	u32 div, sel;

	switch (clk_id) {
	case PLL_AUPLL:
		rockchip_pll_set_rate(&rv1126b_pll_clks[AUPLL],
				      cru_base, AUPLL, rate);
		priv->aupll_hz = 0;
		break;
	case PLL_GPLL:
		rockchip_pll_set_rate(&rv1126b_pll_clks[GPLL],
				      cru_base, GPLL, rate);
		priv->gpll_hz = 0;
		break;
	case PLL_CPLL:
		rockchip_pll_set_rate(&rv1126b_pll_clks[CPLL],
				      cru_base, CPLL, rate);
		priv->cpll_hz = 0;
		break;
	case CLK_CPLL_DIV20:
		if (!RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_CPLL_DIV20_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV20_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(1));
		break;
	case CLK_CPLL_DIV10:
		if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_CPLL_DIV10_DIV_MASK, 1))
			sel = CLK_CPLL_DIV10_SEL_GPLL;
		else if (RATE_TO_DIV_PLL(div, CLK_AISP_PLL_SRC, rate, CLK_CPLL_DIV10_DIV_MASK, 0))
			sel = CLK_CPLL_DIV10_SEL_AISP_PLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV10_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_CPLL_DIV10_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(1));
		break;
	case CLK_CPLL_DIV8:
		if (!RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_CPLL_DIV8_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV8_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(1));
		break;
	case CLK_GPLL_DIV6:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV6_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV6_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(2));
		break;
	case CLK_AISP_PLL_SRC:
		if (rate == RATE_PLL(PLL_GPLL))
			sel = CLK_AISP_PLL_SRC_SEL_GPLL;
		else if (rate == RATE_PLL(PLL_AUPLL))
			sel = CLK_AISP_PLL_SRC_SEL_AUPLL;
		else if (rate == RATE_PLL(PLL_CPLL))
			sel = CLK_AISP_PLL_SRC_SEL_CPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_AISP_PLL_SRC_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(62));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_pll_get_rate(priv, clk_id);
}

static ulong rv1126b_i2c_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
	case CLK_I2C_BUS_SRC:
		con = readl(RV1126B_CLKSEL_CON(50));
		sel = FIELD_GET(CLK_I2C_BUS_SRC_SEL_MASK, con);
		if (sel == CLK_I2C_BUS_SRC_SEL_200M)
			return RATE_PLL(CLK_GPLL_DIV6);
		else
			return OSC_HZ;
	case CLK_I2C2:
		con = readl(RV1126B_PMU_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_I2C2_SEL_MASK, con);
		if (sel == CLK_I2C2_SEL_100M)
			return RATE_PLL(CLK_CPLL_DIV10);
		else if (sel == CLK_I2C2_SEL_RCOSC)
			return RC_OSC_HZ;
		else
			return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rv1126b_i2c_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	switch (clk_id) {
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
	case CLK_I2C_BUS_SRC:
		if (rate >= RATE_PLL(CLK_GPLL_DIV6))
			sel = CLK_I2C_BUS_SRC_SEL_200M;
		else
			sel = CLK_I2C_BUS_SRC_SEL_24M;
		writel(FIELD_PREP_WM16(CLK_I2C_BUS_SRC_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(50));
		break;
	case CLK_I2C2:
		if (rate >= RC_OSC_HZ)
			sel = CLK_I2C2_SEL_RCOSC;
		else if (rate >= RATE_PLL(CLK_CPLL_DIV10))
			sel = CLK_I2C2_SEL_100M;
		else
			sel = CLK_I2C2_SEL_24M;
		writel(FIELD_PREP_WM16(CLK_I2C2_SEL_MASK, sel),
		       RV1126B_PMU_CLKSEL_CON(2));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_i2c_get_rate(priv, clk_id);
}

static ulong rv1126b_mmc_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CCLK_SDMMC0:
		con = readl(RV1126B_CLKSEL_CON(45));
		break;
	case CCLK_SDMMC1:
		con = readl(RV1126B_CLKSEL_CON(46));
		break;
	case CCLK_EMMC:
		con = readl(RV1126B_CLKSEL_CON(47));
		break;
	case SCLK_2X_FSPI0:
		con = readl(RV1126B_CLKSEL_CON(48));
		break;
	default:
		return -ENOENT;
	}

	sel = FIELD_GET(CCLK_SDMMC_SEL_MASK, con);
	div = FIELD_GET(CCLK_SDMMC_DIV_MASK, con);

	if (sel == CCLK_SDMMC_SEL_GPLL)
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	else if (sel == CCLK_SDMMC_SEL_CPLL)
		return DIV_TO_RATE_PLL(PLL_CPLL, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1126b_mmc_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 con, div, sel;

	if (RATE_TO_DIV_OSC(div, rate, CCLK_SDMMC_DIV_MASK, 1))
		sel = CCLK_SDMMC_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CCLK_SDMMC_DIV_MASK, 1))
		sel = CCLK_SDMMC_SEL_CPLL;
	else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CCLK_SDMMC_DIV_MASK, 0))
		sel = CCLK_SDMMC_SEL_GPLL;
	else
		return -EINVAL;

	con = FIELD_PREP_WM16(CCLK_SDMMC_SEL_MASK, sel) |
	      FIELD_PREP_WM16(CCLK_SDMMC_DIV_MASK, div - 1);

	switch (clk_id) {
	case CCLK_SDMMC0:
		writel(con, RV1126B_CLKSEL_CON(45));
		break;
	case CCLK_SDMMC1:
		writel(con, RV1126B_CLKSEL_CON(46));
		break;
	case CCLK_EMMC:
		writel(con, RV1126B_CLKSEL_CON(47));
		break;
	case SCLK_2X_FSPI0:
		writel(con, RV1126B_CLKSEL_CON(48));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_mmc_get_rate(priv, clk_id);
}

static ulong rv1126b_fspi1_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	con = readl(RV1126B_PMU1_CLKSEL_CON(0));
	sel = FIELD_GET(SCLK_1X_FSPI1_SEL_MASK, con);
	div = FIELD_GET(SCLK_1X_FSPI1_DIV_MASK, con);

	if (sel == SCLK_1X_FSPI1_SEL_100M)
		return DIV_TO_RATE_PLL(CLK_CPLL_DIV10, div);
	else if (sel == SCLK_1X_FSPI1_SEL_RCOSC)
		return DIV_TO_RATE(RC_OSC_HZ, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1126b_fspi1_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				    ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, SCLK_1X_FSPI1_DIV_MASK, 1))
		sel = SCLK_1X_FSPI1_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, CLK_CPLL_DIV10, rate, SCLK_1X_FSPI1_DIV_MASK, 0))
		sel = SCLK_1X_FSPI1_SEL_100M;
	else if (RATE_TO_DIV(div, RC_OSC_HZ, rate, SCLK_1X_FSPI1_DIV_MASK, 0))
		sel = SCLK_1X_FSPI1_SEL_RCOSC;
	else
		return -EINVAL;

	writel(FIELD_PREP_WM16(SCLK_1X_FSPI1_SEL_MASK, sel) |
	       FIELD_PREP_WM16(SCLK_1X_FSPI1_DIV_MASK, div - 1),
	       RV1126B_PMU1_CLKSEL_CON(0));

	return rv1126b_fspi1_get_rate(priv, clk_id);
}

static ulong rv1126b_spi_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_SPI0:
		con = readl(RV1126B_CLKSEL_CON(50));
		sel = FIELD_GET(CLK_SPI0_SEL_MASK, con);
		break;
	case CLK_SPI1:
		con = readl(RV1126B_CLKSEL_CON(50));
		sel = FIELD_GET(CLK_SPI1_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_SPI_SEL_200M)
		return RATE_PLL(CLK_GPLL_DIV6);
	else if (sel == CLK_SPI_SEL_100M)
		return RATE_PLL(CLK_CPLL_DIV10);
	else if (sel == CLK_SPI_SEL_50M)
		return RATE_PLL(CLK_CPLL_DIV20);
	else
		return OSC_HZ;
}

static ulong rv1126b_spi_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_GPLL_DIV6))
		sel = CLK_SPI_SEL_200M;
	else if (rate >= RATE_PLL(CLK_CPLL_DIV10))
		sel = CLK_SPI_SEL_100M;
	else if (rate >= RATE_PLL(CLK_CPLL_DIV20))
		sel = CLK_SPI_SEL_50M;
	else
		sel = CLK_SPI_SEL_24M;

	switch (clk_id) {
	case CLK_SPI0:
		writel(FIELD_PREP_WM16(CLK_SPI0_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(50));
		break;
	case CLK_SPI1:
		writel(FIELD_PREP_WM16(CLK_SPI1_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(50));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_spi_get_rate(priv, clk_id);
}

static ulong rv1126b_pwm_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CLK_PWM0:
		con = readl(RV1126B_CLKSEL_CON(50));
		sel = FIELD_GET(CLK_PWM0_SEL_MASK, con);
		break;
	case CLK_PWM2:
		con = readl(RV1126B_CLKSEL_CON(50));
		sel = FIELD_GET(CLK_PWM2_SEL_MASK, con);
		break;
	case CLK_PWM3:
		con = readl(RV1126B_CLKSEL_CON(50));
		sel = FIELD_GET(CLK_PWM3_SEL_MASK, con);
		break;
	case CLK_PWM1:
		con = readl(RV1126B_PMU_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_PWM1_SEL_MASK, con);
		div = FIELD_GET(CLK_PWM1_DIV_MASK, con);
		if (sel == CLK_PWM1_SEL_100M)
			return DIV_TO_RATE_PLL(CLK_CPLL_DIV10, div);
		else if (sel == CLK_PWM1_SEL_RCOSC)
			return DIV_TO_RATE(RC_OSC_HZ, div);
		else
			return DIV_TO_RATE_OSC(div);
	default:
		return -ENOENT;
	}

	if (sel == CLK_PWM_SEL_100M)
		return RATE_PLL(CLK_CPLL_DIV10);
	else
		return OSC_HZ;
}

static ulong rv1126b_pwm_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 div, sel;

	if (rate >= RATE_PLL(CLK_CPLL_DIV10))
		sel = CLK_PWM_SEL_100M;
	else
		sel = CLK_PWM_SEL_24M;

	switch (clk_id) {
	case CLK_PWM0:
		writel(FIELD_PREP_WM16(CLK_PWM0_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(50));
		break;
	case CLK_PWM2:
		writel(FIELD_PREP_WM16(CLK_PWM2_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(50));
		break;
	case CLK_PWM3:
		writel(FIELD_PREP_WM16(CLK_PWM3_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(50));
		break;
	case CLK_PWM1:
		if (RATE_TO_DIV_OSC(div, rate, CLK_PWM1_DIV_MASK, 1))
			sel = CLK_PWM1_SEL_24M;
		else if (RATE_TO_DIV_PLL(div, CLK_CPLL_DIV10, rate, CLK_PWM1_DIV_MASK, 0))
			sel = CLK_PWM1_SEL_100M;
		else if (RATE_TO_DIV(div, RC_OSC_HZ, rate, CLK_PWM1_DIV_MASK, 0))
			sel = CLK_PWM1_SEL_RCOSC;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_PWM1_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_PWM1_DIV_MASK, div - 1),
		       RV1126B_PMU_CLKSEL_CON(2));
		break;

	default:
		return -ENOENT;
	}

	return rv1126b_pwm_get_rate(priv, clk_id);
}

static ulong rv1126b_adc_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CLK_SARADC0_SRC:
	case CLK_SARADC0:
		con = readl(RV1126B_CLKSEL_CON(63));
		sel = FIELD_GET(CLK_SARADC0_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_SARADC0_SRC_DIV_MASK, con);
		break;
	case CLK_SARADC1_SRC:
	case CLK_SARADC1:
		con = readl(RV1126B_CLKSEL_CON(63));
		sel = FIELD_GET(CLK_SARADC1_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_SARADC1_SRC_DIV_MASK, con);
		break;
	case CLK_SARADC2_SRC:
	case CLK_SARADC2:
		con = readl(RV1126B_CLKSEL_CON(63));
		sel = FIELD_GET(CLK_SARADC2_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_SARADC2_SRC_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_SARADC_SRC_SEL_200M)
		return DIV_TO_RATE_PLL(CLK_GPLL_DIV6, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1126b_adc_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, CLK_SARADC0_SRC_DIV_MASK, 1))
		sel = CLK_SARADC_SRC_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, CLK_GPLL_DIV6, rate, CLK_SARADC0_SRC_DIV_MASK, 0))
		sel = CLK_SARADC_SRC_SEL_200M;
	else
		return -EINVAL;

	switch (clk_id) {
	case CLK_SARADC0_SRC:
	case CLK_SARADC0:
		writel(FIELD_PREP_WM16(CLK_SARADC0_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_SARADC0_SRC_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(63));
		break;
	case CLK_SARADC1_SRC:
	case CLK_SARADC1:
		writel(FIELD_PREP_WM16(CLK_SARADC1_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_SARADC1_SRC_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(63));
		break;
	case CLK_SARADC2_SRC:
	case CLK_SARADC2:
		writel(FIELD_PREP_WM16(CLK_SARADC2_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_SARADC2_SRC_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(63));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_adc_get_rate(priv, clk_id);
}

static ulong rv1126b_wdt_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case TCLK_WDT_NS_SRC:
	case TCLK_WDT_NS:
		con = readl(RV1126B_CLKSEL_CON(46));
		sel = FIELD_GET(TCLK_WDT_NS_SRC_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == TCLK_WDT_NS_SRC_SEL_100M)
		return RATE_PLL(CLK_CPLL_DIV10);
	else
		return OSC_HZ;
}

static ulong rv1126b_wdt_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_CPLL_DIV10))
		sel = TCLK_WDT_NS_SRC_SEL_100M;
	else
		sel = TCLK_WDT_NS_SRC_SEL_24M;

	switch (clk_id) {
	case TCLK_WDT_NS_SRC:
	case TCLK_WDT_NS:
		writel(FIELD_PREP_WM16(TCLK_WDT_NS_SRC_SEL_MASK, sel),
		       RV1126B_CLKSEL_CON(46));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_wdt_get_rate(priv, clk_id);
}

static ulong rv1126b_frac_src_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	con = readl(RV1126B_CLKSEL_CON(10));

	switch (clk_id) {
	case CLK_AUDIO_FRAC0_SRC:
		sel = FIELD_GET(CLK_AUDIO_FRAC0_SRC_SEL_MASK, con);
		break;
	case CLK_AUDIO_FRAC1_SRC:
		sel = FIELD_GET(CLK_AUDIO_FRAC1_SRC_SEL_MASK, con);
		break;
	case CLK_CM_FRAC0_SRC:
		sel = FIELD_GET(CLK_CM_FRAC0_SRC_SEL_MASK, con);
		break;
	case CLK_CM_FRAC1_SRC:
		sel = FIELD_GET(CLK_CM_FRAC1_SRC_SEL_MASK, con);
		break;
	case CLK_CM_FRAC2_SRC:
		sel = FIELD_GET(CLK_CM_FRAC2_SRC_SEL_MASK, con);
		break;
	case CLK_UART_FRAC0_SRC:
		sel = FIELD_GET(CLK_UART_FRAC0_SRC_SEL_MASK, con);
		break;
	case CLK_UART_FRAC1_SRC:
		sel = FIELD_GET(CLK_UART_FRAC1_SRC_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	switch (clk_id) {
	case CLK_AUDIO_FRAC0_SRC:
	case CLK_AUDIO_FRAC1_SRC:
		if (sel == CLK_FRAC_SRC_SEL_GPLL)
			return RATE_PLL(PLL_GPLL);
		else if (sel == CLK_FRAC_SRC_SEL_AUPLL)
			return RATE_PLL(PLL_AUPLL);
		else
			return OSC_HZ;
	case CLK_CM_FRAC0_SRC:
	case CLK_CM_FRAC1_SRC:
	case CLK_CM_FRAC2_SRC:
		if (sel == CLK_FRAC_SRC_SEL_GPLL)
			return RATE_PLL(PLL_GPLL);
		else if (sel == CLK_FRAC_SRC_SEL_AUPLL)
			return RATE_PLL(PLL_AUPLL);
		else if (sel == CLK_FRAC_SRC_SEL_CPLL)
			return RATE_PLL(PLL_CPLL);
		else
			return OSC_HZ;
	case CLK_UART_FRAC0_SRC:
	case CLK_UART_FRAC1_SRC:
		if (sel == CLK_UART_FRAC_SRC_SEL_GPLL)
			return RATE_PLL(PLL_GPLL);
		else if (sel == CLK_UART_FRAC_SRC_SEL_CPLL)
			return RATE_PLL(PLL_CPLL);
		else
			return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rv1126b_frac_src_set_rate(struct rv1126b_clk_priv *priv,
				       ulong clk_id, ulong rate)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_AUDIO_FRAC0_SRC:
	case CLK_AUDIO_FRAC1_SRC:
		if (rate == OSC_HZ)
			sel = CLK_FRAC_SRC_SEL_24M;
		else if (rate == RATE_PLL(PLL_GPLL))
			sel = CLK_FRAC_SRC_SEL_GPLL;
		else if (rate == RATE_PLL(PLL_AUPLL))
			sel = CLK_FRAC_SRC_SEL_AUPLL;
		else
			return -EINVAL;
		break;
	case CLK_CM_FRAC0_SRC:
	case CLK_CM_FRAC1_SRC:
	case CLK_CM_FRAC2_SRC:
		if (rate == OSC_HZ)
			sel = CLK_FRAC_SRC_SEL_24M;
		else if (rate == RATE_PLL(PLL_GPLL))
			sel = CLK_FRAC_SRC_SEL_GPLL;
		else if (rate == RATE_PLL(PLL_AUPLL))
			sel = CLK_FRAC_SRC_SEL_AUPLL;
		else if (rate == RATE_PLL(PLL_CPLL))
			sel = CLK_FRAC_SRC_SEL_CPLL;
		else
			return -EINVAL;
		break;
	case CLK_UART_FRAC0_SRC:
	case CLK_UART_FRAC1_SRC:
		if (rate == OSC_HZ)
			sel = CLK_UART_FRAC_SRC_SEL_24M;
		else if (rate == RATE_PLL(PLL_GPLL))
			sel = CLK_UART_FRAC_SRC_SEL_GPLL;
		else if (rate == RATE_PLL(PLL_CPLL))
			sel = CLK_UART_FRAC_SRC_SEL_CPLL;
		else
			return -EINVAL;
		break;
	default:
		return -ENOENT;
	}

	switch (clk_id) {
	case CLK_AUDIO_FRAC0_SRC:
		con = FIELD_PREP_WM16(CLK_AUDIO_FRAC0_SRC_SEL_MASK, sel);
		break;
	case CLK_AUDIO_FRAC1_SRC:
		con = FIELD_PREP_WM16(CLK_AUDIO_FRAC1_SRC_SEL_MASK, sel);
		break;
	case CLK_CM_FRAC0_SRC:
		con = FIELD_PREP_WM16(CLK_CM_FRAC0_SRC_SEL_MASK, sel);
		break;
	case CLK_CM_FRAC1_SRC:
		con = FIELD_PREP_WM16(CLK_CM_FRAC1_SRC_SEL_MASK, sel);
		break;
	case CLK_CM_FRAC2_SRC:
		con = FIELD_PREP_WM16(CLK_CM_FRAC2_SRC_SEL_MASK, sel);
		break;
	case CLK_UART_FRAC0_SRC:
		con = FIELD_PREP_WM16(CLK_UART_FRAC0_SRC_SEL_MASK, sel);
		break;
	case CLK_UART_FRAC1_SRC:
		con = FIELD_PREP_WM16(CLK_UART_FRAC1_SRC_SEL_MASK, sel);
		break;
	default:
		return -ENOENT;
	}

	writel(con, RV1126B_CLKSEL_CON(10));

	return rv1126b_frac_src_get_rate(priv, clk_id);
}

/*
 *
 * rational_best_approximation(31415, 10000,
 *		(1 << 8) - 1, (1 << 5) - 1, &n, &d);
 *
 * you may look at given_numerator as a fixed point number,
 * with the fractional part size described in given_denominator.
 *
 * for theoretical background, see:
 * http://en.wikipedia.org/wiki/Continued_fraction
 */
static void rational_best_approximation(unsigned long given_numerator,
					unsigned long given_denominator,
					unsigned long max_numerator,
					unsigned long max_denominator,
					unsigned long *best_numerator,
					unsigned long *best_denominator)
{
	unsigned long n, d, n0, d0, n1, d1;

	n = given_numerator;
	d = given_denominator;
	n0 = 0;
	d1 = 0;
	n1 = 1;
	d0 = 1;
	for (;;) {
		unsigned long t, a;

		if (n1 > max_numerator || d1 > max_denominator) {
			n1 = n0;
			d1 = d0;
			break;
		}
		if (d == 0)
			break;
		t = d;
		a = n / d;
		d = n % d;
		n = t;
		t = n0 + a * n1;
		n0 = n1;
		n1 = t;
		t = d0 + a * d1;
		d0 = d1;
		d1 = t;
	}
	*best_numerator = n1;
	*best_denominator = d1;
}

static ulong rv1126b_frac_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	ulong m, n, prate, src_id;
	u32 con_h, con_l;

	switch (clk_id) {
	case CLK_AUDIO_FRAC0:
		con_l = readl(RV1126B_CLKSEL_CON(30));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_AUDIO_FRAC0_DIV_H);
		src_id = CLK_AUDIO_FRAC0_SRC;
		break;
	case CLK_AUDIO_FRAC1:
		con_l = readl(RV1126B_CLKSEL_CON(31));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_AUDIO_FRAC1_DIV_H);
		src_id = CLK_AUDIO_FRAC1_SRC;
		break;
	case CLK_CM_FRAC0:
		con_l = readl(RV1126B_CLKSEL_CON(25));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_CM_FRAC0_DIV_H);
		src_id = CLK_CM_FRAC0_SRC;
		break;
	case CLK_CM_FRAC1:
		con_l = readl(RV1126B_CLKSEL_CON(26));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_CM_FRAC1_DIV_H);
		src_id = CLK_CM_FRAC1_SRC;
		break;
	case CLK_CM_FRAC2:
		con_l = readl(RV1126B_CLKSEL_CON(27));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_CM_FRAC2_DIV_H);
		src_id = CLK_CM_FRAC2_SRC;
		break;
	case CLK_UART_FRAC0:
		con_l = readl(RV1126B_CLKSEL_CON(28));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_UART_FRAC0_DIV_H);
		src_id = CLK_UART_FRAC0_SRC;
		break;
	case CLK_UART_FRAC1:
		con_l = readl(RV1126B_CLKSEL_CON(29));
		con_h = readl(RV1126B_TOPCRU_BASE + RV1126B_CLK_UART_FRAC1_DIV_H);
		src_id = CLK_UART_FRAC1_SRC;
		break;
	default:
		return -ENOENT;
	}

	prate = rv1126b_frac_src_get_rate(priv, src_id);
	if (IS_ERR_VALUE(prate))
		return prate;

	m = FIELD_GET(CLK_FRAC_NUMERATOR_MASK, con_l) |
	    (FIELD_GET(CLK_FRAC_H_NUMERATOR_MASK, con_h) << 16);
	n = FIELD_GET(CLK_FRAC_DENOMINATOR_MASK, con_l) |
	    (FIELD_GET(CLK_FRAC_H_DENOMINATOR_MASK, con_h) << 16);

	return prate * m / n;
}

static ulong rv1126b_frac_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				   ulong rate)
{
	u32 con_h, con_l, val;
	ulong m, n, prate;

	switch (clk_id) {
	case CLK_AUDIO_FRAC0:
		prate = rv1126b_frac_src_get_rate(priv, CLK_AUDIO_FRAC0_SRC);
		break;
	case CLK_AUDIO_FRAC1:
		prate = rv1126b_frac_src_get_rate(priv, CLK_AUDIO_FRAC1_SRC);
		break;
	case CLK_CM_FRAC0:
		prate = rv1126b_frac_src_get_rate(priv, CLK_CM_FRAC0_SRC);
		break;
	case CLK_CM_FRAC1:
		prate = rv1126b_frac_src_get_rate(priv, CLK_CM_FRAC1_SRC);
		break;
	case CLK_CM_FRAC2:
		prate = rv1126b_frac_src_get_rate(priv, CLK_CM_FRAC2_SRC);
		break;
	case CLK_UART_FRAC0:
		prate = rv1126b_frac_src_get_rate(priv, CLK_UART_FRAC0_SRC);
		break;
	case CLK_UART_FRAC1:
		prate = rv1126b_frac_src_get_rate(priv, CLK_UART_FRAC1_SRC);
		break;
	default:
		return -ENOENT;
	}
	if (IS_ERR_VALUE(prate))
		return prate;

	rational_best_approximation(rate, prate,
				    GENMASK(24 - 1, 0),
				    GENMASK(24 - 1, 0),
				    &m, &n);

	if (m < 4 && m != 0) {
		if (n % 2 == 0)
			val = 1;
		else
			val = DIV_ROUND_UP(4, m);

		n *= val;
		m *= val;
		if (n > GENMASK(24 - 1, 0))
			n = GENMASK(24 - 1, 0);
	}

	con_l = FIELD_PREP(CLK_FRAC_NUMERATOR_MASK, m & GENMASK(16 - 1, 0)) |
		FIELD_PREP(CLK_FRAC_DENOMINATOR_MASK, n & GENMASK(16 - 1, 0));
	con_h = FIELD_PREP(CLK_FRAC_H_NUMERATOR_MASK, (m & GENMASK(24 - 1, 16)) >> 16) |
		FIELD_PREP(CLK_FRAC_H_DENOMINATOR_MASK, (n & GENMASK(24 - 1, 16)) >> 16);

	switch (clk_id) {
	case CLK_AUDIO_FRAC0:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_AUDIO_FRAC0_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(30));
		break;
	case CLK_AUDIO_FRAC1:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_AUDIO_FRAC1_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(31));
		break;
	case CLK_CM_FRAC0:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_CM_FRAC0_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(25));
		break;
	case CLK_CM_FRAC1:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_CM_FRAC1_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(26));
		break;
	case CLK_CM_FRAC2:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_CM_FRAC2_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(27));
		break;
	case CLK_UART_FRAC0:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_UART_FRAC0_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(28));
		break;
	case CLK_UART_FRAC1:
		writel(con_h, RV1126B_TOPCRU_BASE + RV1126B_CLK_UART_FRAC1_DIV_H);
		writel(con_l, RV1126B_CLKSEL_CON(29));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_frac_get_rate(priv, clk_id);
}

static ulong rv1126b_uart_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case SCLK_UART0_SRC:
		con = readl(RV1126B_CLKSEL_CON(12));
		sel = FIELD_GET(SCLK_UART0_SRC_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART0_SRC_DIV_MASK, con);
		break;
	case SCLK_UART1:
		con = readl(RV1126B_CLKSEL_CON(12));
		sel = FIELD_GET(SCLK_UART1_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART1_DIV_MASK, con);
		break;
	case SCLK_UART2:
		con = readl(RV1126B_CLKSEL_CON(13));
		sel = FIELD_GET(SCLK_UART2_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART2_DIV_MASK, con);
		break;
	case SCLK_UART3:
		con = readl(RV1126B_CLKSEL_CON(13));
		sel = FIELD_GET(SCLK_UART3_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART3_DIV_MASK, con);
		break;
	case SCLK_UART4:
		con = readl(RV1126B_CLKSEL_CON(14));
		sel = FIELD_GET(SCLK_UART4_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART4_DIV_MASK, con);
		break;
	case SCLK_UART5:
		con = readl(RV1126B_CLKSEL_CON(14));
		sel = FIELD_GET(SCLK_UART5_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART5_DIV_MASK, con);
		break;
	case SCLK_UART6:
		con = readl(RV1126B_CLKSEL_CON(15));
		sel = FIELD_GET(SCLK_UART6_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART6_DIV_MASK, con);
		break;
	case SCLK_UART7:
		con = readl(RV1126B_CLKSEL_CON(15));
		sel = FIELD_GET(SCLK_UART7_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART7_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == SCLK_UART_SEL_CM_FRAC0)
		return DIV_TO_RATE(rv1126b_frac_get_rate(priv, CLK_CM_FRAC0), div);
	else if (sel == SCLK_UART_SEL_CM_FRAC1)
		return DIV_TO_RATE(rv1126b_frac_get_rate(priv, CLK_CM_FRAC1), div);
	else if (sel == SCLK_UART_SEL_CM_FRAC2)
		return DIV_TO_RATE(rv1126b_frac_get_rate(priv, CLK_CM_FRAC2), div);
	else if (sel == SCLK_UART_SEL_UART_FRAC0)
		return DIV_TO_RATE(rv1126b_frac_get_rate(priv, CLK_UART_FRAC0), div);
	else if (sel == SCLK_UART_SEL_UART_FRAC1)
		return DIV_TO_RATE(rv1126b_frac_get_rate(priv, CLK_UART_FRAC1), div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1126b_uart_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				   ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, SCLK_UART0_SRC_DIV_MASK, 1))
		sel = SCLK_UART_SEL_24M;
	else if (RATE_TO_DIV(div, rv1126b_frac_get_rate(priv, CLK_CM_FRAC0),
			     rate, SCLK_UART0_SRC_DIV_MASK, 1))
		sel = SCLK_UART_SEL_CM_FRAC0;
	else if (RATE_TO_DIV(div, rv1126b_frac_get_rate(priv, CLK_CM_FRAC1),
			     rate, SCLK_UART0_SRC_DIV_MASK, 1))
		sel = SCLK_UART_SEL_CM_FRAC1;
	else if (RATE_TO_DIV(div, rv1126b_frac_get_rate(priv, CLK_CM_FRAC2),
			     rate, SCLK_UART0_SRC_DIV_MASK, 1))
		sel = SCLK_UART_SEL_CM_FRAC2;
	else if (RATE_TO_DIV(div, rv1126b_frac_get_rate(priv, CLK_UART_FRAC0),
			     rate, SCLK_UART0_SRC_DIV_MASK, 1))
		sel = SCLK_UART_SEL_UART_FRAC0;
	else if (RATE_TO_DIV(div, rv1126b_frac_get_rate(priv, CLK_UART_FRAC1),
			     rate, SCLK_UART0_SRC_DIV_MASK, 1))
		sel = SCLK_UART_SEL_UART_FRAC1;
	else if (RATE_TO_DIV_OSC(div, rate, SCLK_UART0_SRC_DIV_MASK, 0))
		sel = SCLK_UART_SEL_24M;
	else
		return -EINVAL;

	switch (clk_id) {
	case SCLK_UART0_SRC:
		writel(FIELD_PREP_WM16(SCLK_UART0_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART0_SRC_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(12));
		break;
	case SCLK_UART1:
		writel(FIELD_PREP_WM16(SCLK_UART1_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART1_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(12));
		break;
	case SCLK_UART2:
		writel(FIELD_PREP_WM16(SCLK_UART2_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART2_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(13));
		break;
	case SCLK_UART3:
		writel(FIELD_PREP_WM16(SCLK_UART3_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART3_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(13));
		break;
	case SCLK_UART4:
		writel(FIELD_PREP_WM16(SCLK_UART4_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART4_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(14));
		break;
	case SCLK_UART5:
		writel(FIELD_PREP_WM16(SCLK_UART5_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART5_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(14));
		break;
	case SCLK_UART6:
		writel(FIELD_PREP_WM16(SCLK_UART6_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART6_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(15));
		break;
	case SCLK_UART7:
		writel(FIELD_PREP_WM16(SCLK_UART7_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART7_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(15));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_uart_get_rate(priv, clk_id);
}

static ulong rv1126b_uart0_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	con = readl(RV1126B_PMU_CLKSEL_CON(3));
	sel = FIELD_GET(SCLK_UART0_SEL_MASK, con);

	if (sel == SCLK_UART0_SEL_UART0_SRC)
		return rv1126b_uart_get_rate(priv, SCLK_UART0_SRC);
	else if (sel == SCLK_UART0_SEL_RCOSC)
		return RC_OSC_HZ;
	else
		return OSC_HZ;
}

static ulong rv1126b_uart0_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				    ulong rate)
{
	ulong ret;
	u32 sel;

	if (rate == OSC_HZ) {
		sel = SCLK_UART0_SEL_24M;
	} else if (rate == RC_OSC_HZ) {
		sel = SCLK_UART0_SEL_RCOSC;
	} else {
		ret = rv1126b_uart_set_rate(priv, SCLK_UART0_SRC, rate);
		if (IS_ERR_VALUE(ret))
			return ret;

		sel = SCLK_UART0_SEL_UART0_SRC;
	}

	writel(FIELD_PREP_WM16(SCLK_UART0_SEL_MASK, sel),
	       RV1126B_PMU_CLKSEL_CON(3));

	return rv1126b_uart0_get_rate(priv, clk_id);
}

static ulong rv1126b_mac_get_rate(struct rv1126b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CLK_GMAC_125M:
		return RATE_PLL(CLK_CPLL_DIV8);
	case CLK_MAC_OUT2IO:
		con = readl(RV1126B_CLKSEL_CON(69));
		sel = FIELD_GET(CLK_MAC_OUT2IO_SEL_MASK, con);
		div = FIELD_GET(CLK_MAC_OUT2IO_DIV_MASK, con);
		if (sel == CLK_MAC_OUT2IO_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else if (sel == CLK_MAC_OUT2IO_SEL_GPLL)
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
		else
			return DIV_TO_RATE_OSC(div);
	default:
		return -ENOENT;
	}
}

static ulong rv1126b_mac_set_rate(struct rv1126b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 div, sel;

	switch (clk_id) {
	case CLK_GMAC_125M:
		break;
	case CLK_MAC_OUT2IO:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_MAC_OUT2IO_DIV_MASK, 1))
			sel = CLK_MAC_OUT2IO_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_MAC_OUT2IO_DIV_MASK, 1))
			sel = CLK_MAC_OUT2IO_SEL_GPLL;
		else if (RATE_TO_DIV_OSC(div, rate, CLK_MAC_OUT2IO_DIV_MASK, 0))
			sel = CLK_MAC_OUT2IO_SEL_24M;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_MAC_OUT2IO_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_MAC_OUT2IO_DIV_MASK, div - 1),
		       RV1126B_CLKSEL_CON(69));
		writel(FIELD_PREP_WM16(CLK_MAC_OUT2IO_EN, 0),
		       RV1126B_CLKGATE_CON(15));
		break;
	default:
		return -ENOENT;
	}

	return rv1126b_mac_get_rate(priv, clk_id);
}

static ulong rv1126b_clk_get_rate(struct clk *clk)
{
	struct rv1126b_clk_priv *priv = dev_get_priv(clk->dev);
	ulong rate = 0;

	switch (clk->id) {
	case PLL_AUPLL:
	case PLL_GPLL:
	case PLL_CPLL:
	case CLK_CPLL_DIV20:
	case CLK_CPLL_DIV10:
	case CLK_CPLL_DIV8:
	case CLK_GPLL_DIV6:
	case CLK_AISP_PLL_SRC:
		rate = rv1126b_pll_get_rate(priv, clk->id);
		break;
	case CCLK_SDMMC0:
	case CCLK_SDMMC1:
	case CCLK_EMMC:
	case SCLK_2X_FSPI0:
		rate = rv1126b_mmc_get_rate(priv, clk->id);
		break;
	case SCLK_1X_FSPI1:
		rate = rv1126b_fspi1_get_rate(priv, clk->id);
		break;
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
	case CLK_I2C_BUS_SRC:
		rate = rv1126b_i2c_get_rate(priv, clk->id);
		break;
	case CLK_SPI0:
	case CLK_SPI1:
		rate = rv1126b_spi_get_rate(priv, clk->id);
		break;
	case CLK_PWM0:
	case CLK_PWM1:
	case CLK_PWM2:
	case CLK_PWM3:
		rate = rv1126b_pwm_get_rate(priv, clk->id);
		break;
	case CLK_SARADC0_SRC:
	case CLK_SARADC0:
	case CLK_SARADC1_SRC:
	case CLK_SARADC1:
	case CLK_SARADC2_SRC:
	case CLK_SARADC2:
		rate = rv1126b_adc_get_rate(priv, clk->id);
		break;
	case TCLK_WDT_NS_SRC:
	case TCLK_WDT_NS:
		rate = rv1126b_wdt_get_rate(priv, clk->id);
		break;
	case CLK_AUDIO_FRAC0_SRC:
	case CLK_AUDIO_FRAC1_SRC:
	case CLK_CM_FRAC0_SRC:
	case CLK_CM_FRAC1_SRC:
	case CLK_CM_FRAC2_SRC:
	case CLK_UART_FRAC0_SRC:
	case CLK_UART_FRAC1_SRC:
		rate = rv1126b_frac_src_get_rate(priv, clk->id);
		break;
	case CLK_AUDIO_FRAC0:
	case CLK_AUDIO_FRAC1:
	case CLK_CM_FRAC0:
	case CLK_CM_FRAC1:
	case CLK_CM_FRAC2:
	case CLK_UART_FRAC0:
	case CLK_UART_FRAC1:
		rate = rv1126b_frac_get_rate(priv, clk->id);
		break;
	case SCLK_UART0_SRC:
	case SCLK_UART1:
	case SCLK_UART2:
	case SCLK_UART3:
	case SCLK_UART4:
	case SCLK_UART5:
	case SCLK_UART6:
	case SCLK_UART7:
		rate = rv1126b_uart_get_rate(priv, clk->id);
		break;
	case SCLK_UART0:
		rate = rv1126b_uart0_get_rate(priv, clk->id);
		break;
	case CLK_GMAC_125M:
	case CLK_MAC_OUT2IO:
		rate = rv1126b_mac_get_rate(priv, clk->id);
		break;
	case CLK_REF_USB3OTG:
	case CLK_TSADC:
	case CLK_TSADC_PHYCTRL:
		rate = OSC_HZ;
		break;
	default:
		rate = -ENOENT;
		break;
	}

	if (IS_ERR_VALUE(rate))
		log_debug("unsupported clk: id=%lu ret=%ld\n",
			  clk->id, (long)rate);

	return rate;
};

static ulong rv1126b_clk_set_rate(struct clk *clk, ulong rate)
{
	struct rv1126b_clk_priv *priv = dev_get_priv(clk->dev);
	ulong ret = 0;

	switch (clk->id) {
	case PLL_AUPLL:
	case PLL_GPLL:
	case PLL_CPLL:
	case CLK_CPLL_DIV20:
	case CLK_CPLL_DIV10:
	case CLK_CPLL_DIV8:
	case CLK_GPLL_DIV6:
	case CLK_AISP_PLL_SRC:
		ret = rv1126b_pll_set_rate(priv, clk->id, rate);
		break;
	case CCLK_SDMMC0:
	case CCLK_SDMMC1:
	case CCLK_EMMC:
	case SCLK_2X_FSPI0:
		ret = rv1126b_mmc_set_rate(priv, clk->id, rate);
		break;
	case SCLK_1X_FSPI1:
		ret = rv1126b_fspi1_set_rate(priv, clk->id, rate);
		break;
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
	case CLK_I2C_BUS_SRC:
		ret = rv1126b_i2c_set_rate(priv, clk->id, rate);
		break;
	case CLK_SPI0:
	case CLK_SPI1:
		ret = rv1126b_spi_set_rate(priv, clk->id, rate);
		break;
	case CLK_PWM0:
	case CLK_PWM1:
	case CLK_PWM2:
	case CLK_PWM3:
		ret = rv1126b_pwm_set_rate(priv, clk->id, rate);
		break;
	case CLK_SARADC0_SRC:
	case CLK_SARADC0:
	case CLK_SARADC1_SRC:
	case CLK_SARADC1:
	case CLK_SARADC2_SRC:
	case CLK_SARADC2:
		ret = rv1126b_adc_set_rate(priv, clk->id, rate);
		break;
	case TCLK_WDT_NS_SRC:
	case TCLK_WDT_NS:
		ret = rv1126b_wdt_set_rate(priv, clk->id, rate);
		break;
	case CLK_AUDIO_FRAC0_SRC:
	case CLK_AUDIO_FRAC1_SRC:
	case CLK_CM_FRAC0_SRC:
	case CLK_CM_FRAC1_SRC:
	case CLK_CM_FRAC2_SRC:
	case CLK_UART_FRAC0_SRC:
	case CLK_UART_FRAC1_SRC:
		ret = rv1126b_frac_src_set_rate(priv, clk->id, rate);
		break;
	case CLK_AUDIO_FRAC0:
	case CLK_AUDIO_FRAC1:
	case CLK_CM_FRAC0:
	case CLK_CM_FRAC1:
	case CLK_CM_FRAC2:
	case CLK_UART_FRAC0:
	case CLK_UART_FRAC1:
		ret = rv1126b_frac_set_rate(priv, clk->id, rate);
		break;
	case SCLK_UART0_SRC:
	case SCLK_UART1:
	case SCLK_UART2:
	case SCLK_UART3:
	case SCLK_UART4:
	case SCLK_UART5:
	case SCLK_UART6:
	case SCLK_UART7:
		ret = rv1126b_uart_set_rate(priv, clk->id, rate);
		break;
	case SCLK_UART0:
		ret = rv1126b_uart0_set_rate(priv, clk->id, rate);
		break;
	case CLK_GMAC_125M:
	case CLK_MAC_OUT2IO:
		ret = rv1126b_mac_set_rate(priv, clk->id, rate);
		break;
	case CLK_REF_USB3OTG:
	case CLK_TSADC:
	case CLK_TSADC_PHYCTRL:
		ret = OSC_HZ;
		break;
	/* Might occur in cru assigned-clocks, can be ignored here */
	case ACLK_VI_ROOT:
		break;
	default:
		ret = -ENOENT;
		break;
	}

	if (IS_ERR_VALUE(ret))
		log_debug("unsupported clk or rate: id=%lu rate=%lu ret=%ld\n",
			  clk->id, rate, (long)ret);

	return ret;
};

static int rv1126b_clk_enable(struct clk *clk)
{
	switch (clk->id) {
	case CLK_MAC_OUT2IO:
		writel(FIELD_PREP_WM16(CLK_MAC_OUT2IO_EN, 0),
		       RV1126B_CLKGATE_CON(15));
		break;
	default:
		return -ENOSYS;
	}

	return 0;
}

static int rv1126b_clk_disable(struct clk *clk)
{
	switch (clk->id) {
	case CLK_MAC_OUT2IO:
		writel(FIELD_PREP_WM16(CLK_MAC_OUT2IO_EN, 1),
		       RV1126B_CLKGATE_CON(15));
		break;
	default:
		return -ENOSYS;
	}

	return 0;
}

static const struct clk_ops rv1126b_clk_ops = {
	.get_rate = rv1126b_clk_get_rate,
	.set_rate = rv1126b_clk_set_rate,
	.enable = rv1126b_clk_enable,
	.disable = rv1126b_clk_disable,
};

static int rv1126b_clk_probe(struct udevice *dev)
{
	struct rv1126b_clk_priv *priv = dev_get_priv(dev);

	if (IS_ENABLED(CONFIG_SPL_BUILD)) {
		/*
		 * Change CLK_CPLL_DIV10 (100M) from using reset default 10 (9)
		 * divider to 12 (11) divider to prevent overclocking to 118.8
		 * MHz when GPLL rate is changed below, after changes: 99 MHz
		 */
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV10_SEL_MASK, CLK_CPLL_DIV10_SEL_GPLL) |
		       FIELD_PREP_WM16(CLK_CPLL_DIV10_DIV_MASK, 11),
		       RV1126B_CLKSEL_CON(1));

		/*
		 * Change CLK_GPLL_DIV6 (200M) from using reset default 4 (3)
		 * divider to 6 (5) divider to prevent overclocking to 297 MHz
		 * when GPLL rate is changed below, after changes: 198 MHz
		 */
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV6_DIV_MASK, 5),
		       RV1126B_CLKSEL_CON(2));
	}

	/* Change GPLL from using reset default 594 MHz to 1188 MHz */
	if (priv->gpll_hz != GPLL_HZ)
		rv1126b_pll_set_rate(priv, PLL_GPLL, GPLL_HZ);

	/* Change CPLL from using reset default 24 MHz to 1000 MHz */
	if (priv->cpll_hz != CPLL_HZ)
		rv1126b_pll_set_rate(priv, PLL_CPLL, CPLL_HZ);

	/* Change AUPLL from using reset default 24 MHz to ~786 MHz */
	if (priv->aupll_hz != AUPLL_HZ)
		rv1126b_pll_set_rate(priv, PLL_AUPLL, AUPLL_HZ);

	return 0;
}

static int rv1126b_clk_bind(struct udevice *dev)
{
	int ret;

	/* Ensure clocks are initialized after bind in SPL build */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		dev_or_flags(dev, DM_FLAG_PROBE_AFTER_BIND);

	/* The sysreset driver does not have a device node, so bind it here */
	ret = rockchip_sysreset_bind(dev, RV1126B_TOPCRU_BASE, RV1126B_GLB_RST_ST,
				     RV1126B_GLB_SRST_FST, RV1126B_GLB_SRST_SND);
	if (ret)
		log_debug("Warning: sysreset bind failed: ret=%d\n", ret);

	if (!CONFIG_IS_ENABLED(RESET_ROCKCHIP))
		return 0;

	ret = rv1126b_reset_bind_lut(dev, RV1126B_SOFTRST_CON00, 180226);
	if (ret)
		log_debug("Warning: software reset bind failed: ret=%d\n", ret);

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
