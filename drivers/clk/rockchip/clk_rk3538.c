// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2025 Rockchip Electronics Co., Ltd
 * Author: Elaine Zhang <zhangqing@rock-chips.com>
 */

#define LOG_CATEGORY UCLASS_CLK

#include <clk-uclass.h>
#include <asm/arch-rockchip/clock.h>
#include <asm/arch-rockchip/cru_rk3538.h>
#include <asm/io.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dt-bindings/clock/rockchip,rk3538-cru.h>
#include <linux/hw_bitfield.h>

#define RATE_PLL(_clk_id)		rk3538_pll_get_rate(priv, _clk_id)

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

static struct rockchip_pll_rate_table rk3538_pll_rates[] = {
	/* _mhz, _refdiv, _fbdiv, _postdiv1, _postdiv2, _dsmpd, _frac */
	RK3036_PLL_RATE(1416000000, 1, 59, 1, 1, 1, 0),
	RK3036_PLL_RATE(1296000000, 1, 54, 1, 1, 1, 0),
	RK3036_PLL_RATE(1200000000, 1, 50, 1, 1, 1, 0),
	RK3036_PLL_RATE(1188000000, 1, 99, 2, 1, 1, 0),
	RK3036_PLL_RATE(1092000000, 2, 91, 1, 1, 1, 0),
	RK3036_PLL_RATE(1008000000, 1, 42, 1, 1, 1, 0),
	RK3036_PLL_RATE(1000000000, 1, 125, 3, 1, 1, 0),
	RK3036_PLL_RATE(996000000, 2, 83, 1, 1, 1, 0),
	RK3036_PLL_RATE(960000000, 1, 40, 1, 1, 1, 0),
	RK3036_PLL_RATE(912000000, 1, 76, 2, 1, 1, 0),
	RK3036_PLL_RATE(816000000, 1, 68, 2, 1, 1, 0),
	RK3036_PLL_RATE(600000000, 1, 50, 2, 1, 1, 0),
	RK3036_PLL_RATE(594000000, 2, 99, 2, 1, 1, 0),
	{ /* sentinel */ },
};

__maybe_unused
static struct rockchip_pll_rate_table rk3538_spll_rates[] = {
	/* _mhz, _refdiv, _fbdiv, _postdiv1, _postdiv2, _dsmpd, _frac */
	RK3036_PLL_RATE(900000000, 1, 75, 2, 1, 1, 0),
	RK3036_PLL_RATE(600000000, 2, 100, 2, 1, 1, 0),
	{ /* sentinel */ },
};

static struct rockchip_pll_clock rk3538_pll_clks[] = {
	[CPLL] = PLL(pll_rk3328, PLL_CPLL, RK3538_PMU_CPLL_CON(0),
		     RK3538_PMU_MODE_CON, 0, 10, 0, rk3538_pll_rates),
	[GPLL] = PLL(pll_rk3328, PLL_GPLL, RK3538_PMU_GPLL_CON(0),
		     RK3538_PMU_MODE_CON, 2, 10, 0, rk3538_pll_rates),
#if IS_ENABLED(CONFIG_SPL_BUILD)
	/*
	 * The SPLL is part of the SPMUCRU, not the main CRU and as
	 * such only directly accessible during the SPL phase.
	 */
	[SPLL] = PLL(pll_rk3328, 0, RK3538_SPMU_SPLL_CON(0),
		     RK3538_SPMU_MODE_CON, 0, 10, 0, rk3538_spll_rates),
#endif
};

static ulong rk3538_pll_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	void * const cru_base = (void *)RK3538_CRU_BASE;
	u32 con, div, sel;

	switch (clk_id) {
	case PLL_CPLL:
		if (!priv->cpll_hz)
			priv->cpll_hz = rockchip_pll_get_rate(&rk3538_pll_clks[CPLL],
							      cru_base, CPLL);
		return priv->cpll_hz;
	case PLL_GPLL:
		if (!priv->gpll_hz)
			priv->gpll_hz = rockchip_pll_get_rate(&rk3538_pll_clks[GPLL],
							      cru_base, GPLL);
		return priv->gpll_hz;
	case PMU_100M_CLK:
		con = readl(RK3538_PMU_CLKSEL_CON(1));
		sel = FIELD_GET(PMU_100M_CLK_SEL_MASK, con);
		div = FIELD_GET(PMU_100M_CLK_DIV_MASK, con);
		if (sel == CLK_PLL_DIV_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_CPLL_DIV20:
		con = readl(RK3538_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_CPLL_DIV20_SEL_MASK, con);
		div = FIELD_GET(CLK_CPLL_DIV20_DIV_MASK, con);
		if (sel == CLK_PLL_DIV_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_CPLL_DIV10:
		con = readl(RK3538_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_CPLL_DIV10_SEL_MASK, con);
		div = FIELD_GET(CLK_CPLL_DIV10_DIV_MASK, con);
		if (sel == CLK_PLL_DIV_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV8:
		con = readl(RK3538_CLKSEL_CON(1));
		div = FIELD_GET(CLK_GPLL_DIV8_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV6:
		con = readl(RK3538_CLKSEL_CON(1));
		div = FIELD_GET(CLK_GPLL_DIV6_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_CPLL_DIV4:
		con = readl(RK3538_CLKSEL_CON(1));
		div = FIELD_GET(CLK_CPLL_DIV4_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_CPLL, div);
	case CLK_GPLL_DIV4:
		con = readl(RK3538_CLKSEL_CON(2));
		div = FIELD_GET(CLK_GPLL_DIV4_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	default:
		return -ENOENT;
	}
}

static ulong rk3538_pll_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	void * const cru_base = (void *)RK3538_CRU_BASE;
	u32 div, sel;

	switch (clk_id) {
	case PLL_CPLL:
		rockchip_pll_set_rate(&rk3538_pll_clks[CPLL],
				      cru_base, CPLL, rate);
		priv->cpll_hz = 0;
		break;
	case PLL_GPLL:
		rockchip_pll_set_rate(&rk3538_pll_clks[GPLL],
				      cru_base, GPLL, rate);
		priv->gpll_hz = 0;
		break;
	case PMU_100M_CLK:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, PMU_100M_CLK_DIV_MASK, 1))
			sel = CLK_PLL_DIV_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, PMU_100M_CLK_DIV_MASK, 0))
			sel = CLK_PLL_DIV_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(PMU_100M_CLK_SEL_MASK, sel) |
		       FIELD_PREP_WM16(PMU_100M_CLK_DIV_MASK, div - 1),
		       RK3538_PMU_CLKSEL_CON(1));
		break;
	case CLK_CPLL_DIV20:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_CPLL_DIV20_DIV_MASK, 1))
			sel = CLK_PLL_DIV_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_CPLL_DIV20_DIV_MASK, 0))
			sel = CLK_PLL_DIV_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV20_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_CPLL_DIV20_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(0));
		break;
	case CLK_CPLL_DIV10:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_CPLL_DIV10_DIV_MASK, 1))
			sel = CLK_PLL_DIV_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_CPLL_DIV10_DIV_MASK, 0))
			sel = CLK_PLL_DIV_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV10_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_CPLL_DIV10_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(0));
		break;
	case CLK_GPLL_DIV8:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV8_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV8_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(1));
		break;
	case CLK_GPLL_DIV6:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV6_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV6_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(1));
		break;
	case CLK_CPLL_DIV4:
		if (!RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_CPLL_DIV4_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_CPLL_DIV4_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(1));
		break;
	case CLK_GPLL_DIV4:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV4_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV4_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(2));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_pll_get_rate(priv, clk_id);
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

static ulong rk3538_bus_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case PCLK_BUS_ROOT:
	case PCLK_TOP_ROOT:
		return RATE_PLL(CLK_CPLL_DIV10);
	case HCLK_BUS_ROOT:
		return RATE_PLL(CLK_GPLL_DIV8);
	case ACLK_BUS_ROOT:
		con = readl(RK3538_CLKSEL_CON(33));
		sel = FIELD_GET(ACLK_BUS_ROOT_SEL_MASK, con);
		if (sel == ACLK_BUS_ROOT_SEL_300M)
			return RATE_PLL(CLK_GPLL_DIV4);
		else if (sel == ACLK_BUS_ROOT_SEL_250M)
			return RATE_PLL(CLK_CPLL_DIV4);
		else
			return RATE_PLL(CLK_GPLL_DIV6);
	default:
		return -ENOENT;
	}
}

static ulong rk3538_bus_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 sel;

	switch (clk_id) {
	case PCLK_BUS_ROOT:
	case PCLK_TOP_ROOT:
	case HCLK_BUS_ROOT:
		break;
	case ACLK_BUS_ROOT:
		if (rate >= RATE_PLL(CLK_GPLL_DIV4))
			sel = ACLK_BUS_ROOT_SEL_300M;
		else if (rate >= RATE_PLL(CLK_CPLL_DIV4))
			sel = ACLK_BUS_ROOT_SEL_250M;
		else
			sel = ACLK_BUS_ROOT_SEL_200M;
		writel(FIELD_PREP_WM16(ACLK_BUS_ROOT_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(33));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_bus_get_rate(priv, clk_id);
}

static ulong rk3538_i2c_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CLK_I2C0:
		con = readl(RK3538_PMU_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_I2C0_SEL_MASK, con);
		div = FIELD_GET(CLK_I2C0_DIV_MASK, con);
		if (sel == CLK_I2C0_SEL_100M)
			return DIV_TO_RATE_PLL(PMU_100M_CLK, div);
		else
			return DIV_TO_RATE_OSC(div);
	case CLK_I2C_BUS_ROOT:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
		con = readl(RK3538_CLKSEL_CON(33));
		sel = FIELD_GET(CLK_I2C_BUS_ROOT_SEL_MASK, con);
		if (sel == CLK_I2C_BUS_ROOT_SEL_200M)
			return RATE_PLL(CLK_GPLL_DIV6);
		else
			return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rk3538_i2c_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div, sel;

	switch (clk_id) {
	case CLK_I2C0:
		if (rate > OSC_HZ && RATE_TO_DIV_PLL(div, PMU_100M_CLK, rate, CLK_I2C0_DIV_MASK, 0))
			sel = CLK_I2C0_SEL_100M;
		else if (RATE_TO_DIV_OSC(div, rate, CLK_I2C0_DIV_MASK, 0))
			sel = CLK_I2C0_SEL_24M;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_I2C0_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_I2C0_DIV_MASK, div - 1),
		       RK3538_PMU_CLKSEL_CON(1));
		break;
	case CLK_I2C_BUS_ROOT:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
		if (rate >= RATE_PLL(CLK_GPLL_DIV6))
			sel = CLK_I2C_BUS_ROOT_SEL_200M;
		else
			sel = CLK_I2C_BUS_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(CLK_I2C_BUS_ROOT_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(33));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_i2c_get_rate(priv, clk_id);
}

static ulong rk3538_spi_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_SPI0:
		con = readl(RK3538_CLKSEL_CON(32));
		sel = FIELD_GET(CLK_SPI0_SEL_MASK, con);
		break;
	case CLK_SPI1:
		con = readl(RK3538_CLKSEL_CON(33));
		sel = FIELD_GET(CLK_SPI1_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_SPI1_SEL_300M)
		return RATE_PLL(CLK_GPLL_DIV4);
	else if (sel == CLK_SPI1_SEL_200M)
		return RATE_PLL(CLK_GPLL_DIV6);
	else if (sel == CLK_SPI1_SEL_100M)
		return RATE_PLL(CLK_CPLL_DIV10);
	else
		return OSC_HZ;
}

static ulong rk3538_spi_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_GPLL_DIV4))
		sel = CLK_SPI1_SEL_300M;
	else if (rate >= RATE_PLL(CLK_GPLL_DIV6))
		sel = CLK_SPI1_SEL_200M;
	else if (rate >= RATE_PLL(CLK_CPLL_DIV10))
		sel = CLK_SPI1_SEL_100M;
	else
		sel = CLK_SPI1_SEL_24M;

	switch (clk_id) {
	case CLK_SPI0:
		writel(FIELD_PREP_WM16(CLK_SPI0_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(32));
		break;
	case CLK_SPI1:
		writel(FIELD_PREP_WM16(CLK_SPI1_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(33));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_spi_get_rate(priv, clk_id);
}

static ulong rk3538_pwm_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CLK_PWM0:
		con = readl(RK3538_PMU_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_PWM0_SEL_MASK, con);
		div = FIELD_GET(CLK_PWM0_DIV_MASK, con);
		if (sel == CLK_PWM0_SEL_100M)
			return DIV_TO_RATE_PLL(PMU_100M_CLK, div);
		else
			return DIV_TO_RATE_OSC(div);
	case CLK_PWM1:
		con = readl(RK3538_CLKSEL_CON(33));
		sel = FIELD_GET(CLK_PWM1_SEL_MASK, con);
		if (sel == CLK_PWM1_SEL_100M)
			return RATE_PLL(CLK_CPLL_DIV10);
		else
			return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rk3538_pwm_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div, sel;

	switch (clk_id) {
	case CLK_PWM0:
		if (rate > OSC_HZ && RATE_TO_DIV_PLL(div, PMU_100M_CLK, rate, CLK_PWM0_DIV_MASK, 0))
			sel = CLK_PWM0_SEL_100M;
		else if (RATE_TO_DIV_OSC(div, rate, CLK_PWM0_DIV_MASK, 0))
			sel = CLK_PWM0_SEL_24M;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_PWM0_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_PWM0_DIV_MASK, div - 1),
		       RK3538_PMU_CLKSEL_CON(2));
		break;
	case CLK_PWM1:
		if (rate >= RATE_PLL(CLK_CPLL_DIV10))
			sel = CLK_PWM1_SEL_100M;
		else
			sel = CLK_PWM1_SEL_24M;
		writel(FIELD_PREP_WM16(CLK_PWM1_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(33));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_pwm_get_rate(priv, clk_id);
}

static ulong rk3538_adc_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CLK_SARADC:
		con = readl(RK3538_CLKSEL_CON(24));
		sel = FIELD_GET(CLK_SARADC_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_SARADC_SRC_DIV_MASK, con);
		if (sel == CLK_SARADC_SRC_SEL_200M)
			return DIV_TO_RATE_PLL(CLK_GPLL_DIV6, div);
		else
			return DIV_TO_RATE_OSC(div);
	case CLK_TSADC:
	case CLK_TSADC_PHYCTRL:
		return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rk3538_adc_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div, sel;

	switch (clk_id) {
	case CLK_SARADC:
		if (RATE_TO_DIV_OSC(div, rate, CLK_SARADC_SRC_DIV_MASK, 1))
			sel = CLK_SARADC_SRC_SEL_24M;
		else if (RATE_TO_DIV_PLL(div, CLK_GPLL_DIV6, rate,
					 CLK_SARADC_SRC_DIV_MASK, 0))
			sel = CLK_SARADC_SRC_SEL_200M;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_SARADC_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_SARADC_SRC_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(24));
		break;
	case CLK_TSADC:
	case CLK_TSADC_PHYCTRL:
		break;
	default:
		return -ENOENT;
	}

	return rk3538_adc_get_rate(priv, clk_id);
}

static ulong rk3538_mmc_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CCLK_SDMMC0:
		con = readl(RK3538_CLKSEL_CON(26));
		sel = FIELD_GET(CCLK_SDMMC0_SEL_MASK, con);
		div = FIELD_GET(CCLK_SDMMC0_DIV_MASK, con);
		break;
	case CCLK_SDMMC1:
		con = readl(RK3538_CLKSEL_CON(23));
		sel = FIELD_GET(CCLK_SDMMC1_SEL_MASK, con);
		div = FIELD_GET(CCLK_SDMMC1_DIV_MASK, con);
		break;
	case CCLK_SDIO:
		con = readl(RK3538_CLKSEL_CON(24));
		sel = FIELD_GET(CCLK_SDIO_SEL_MASK, con);
		div = FIELD_GET(CCLK_SDIO_DIV_MASK, con);
		break;
	case CCLK_EMMC:
		con = readl(RK3538_CLKSEL_CON(27));
		sel = FIELD_GET(CCLK_EMMC_SEL_MASK, con);
		div = FIELD_GET(CCLK_EMMC_DIV_MASK, con);
		break;
	case BCLK_EMMC:
		con = readl(RK3538_CLKSEL_CON(27));
		sel = FIELD_GET(BCLK_EMMC_SEL_MASK, con);
		if (sel == BCLK_EMMC_SEL_200M)
			return RATE_PLL(CLK_GPLL_DIV6);
		else if (sel == BCLK_EMMC_SEL_100M)
			return RATE_PLL(CLK_CPLL_DIV10);
		else if (sel == BCLK_EMMC_SEL_50M)
			return RATE_PLL(CLK_CPLL_DIV20);
		else
			return OSC_HZ;
	case SCLK_2X_FSPI:
		con = readl(RK3538_CLKSEL_CON(28));
		sel = FIELD_GET(SCLK_2X_FSPI_MASK, con);
		div = FIELD_GET(SCLK_2X_FSPI_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CCLK_SDMMC0_SEL_GPLL)
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	else if (sel == CCLK_SDMMC0_SEL_CPLL)
		return DIV_TO_RATE_PLL(PLL_CPLL, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rk3538_mmc_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div, sel;

	if (clk_id == BCLK_EMMC) {
		if (rate >= RATE_PLL(CLK_GPLL_DIV6))
			sel = BCLK_EMMC_SEL_200M;
		else if (rate >= RATE_PLL(CLK_CPLL_DIV10))
			sel = BCLK_EMMC_SEL_100M;
		else if (rate >= RATE_PLL(CLK_CPLL_DIV20))
			sel = BCLK_EMMC_SEL_50M;
		else
			sel = BCLK_EMMC_SEL_24M;

		writel(FIELD_PREP_WM16(BCLK_EMMC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(27));

		return rk3538_mmc_get_rate(priv, clk_id);
	}

	if (RATE_TO_DIV_OSC(div, rate, CCLK_SDMMC0_DIV_MASK, 1))
		sel = CCLK_SDMMC0_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CCLK_SDMMC0_DIV_MASK, 1))
		sel = CCLK_SDMMC0_SEL_CPLL;
	else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CCLK_SDMMC0_DIV_MASK, 0))
		sel = CCLK_SDMMC0_SEL_GPLL;
	else
		return -EINVAL;

	switch (clk_id) {
	case CCLK_SDMMC0:
		writel(FIELD_PREP_WM16(CCLK_SDMMC0_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SDMMC0_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(26));
		break;
	case CCLK_SDMMC1:
		writel(FIELD_PREP_WM16(CCLK_SDMMC1_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SDMMC1_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(23));
		break;
	case CCLK_SDIO:
		writel(FIELD_PREP_WM16(CCLK_SDIO_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SDIO_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(24));
		break;
	case CCLK_EMMC:
		writel(FIELD_PREP_WM16(CCLK_EMMC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_EMMC_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(27));
		break;
	case SCLK_2X_FSPI:
		writel(FIELD_PREP_WM16(SCLK_2X_FSPI_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_2X_FSPI_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(28));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_mmc_get_rate(priv, clk_id);
}

static ulong rk3538_nandc_get_rate(struct rk3538_clk_priv *priv)
{
	u32 con, sel;

	con = readl(RK3538_CLKSEL_CON(33));
	sel = FIELD_GET(NCLK_NANDC_SEL_MASK, con);

	if (sel == NCLK_NANDC_SEL_300M)
		return RATE_PLL(CLK_GPLL_DIV4);
	else if (sel == NCLK_NANDC_SEL_200M)
		return RATE_PLL(CLK_GPLL_DIV6);
	else if (sel == NCLK_NANDC_SEL_150M)
		return RATE_PLL(CLK_GPLL_DIV8);
	else
		return RATE_PLL(CLK_CPLL_DIV10);
}

static ulong rk3538_nandc_set_rate(struct rk3538_clk_priv *priv, ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_GPLL_DIV4))
		sel = NCLK_NANDC_SEL_300M;
	else if (rate >= RATE_PLL(CLK_GPLL_DIV6))
		sel = NCLK_NANDC_SEL_200M;
	else if (rate >= RATE_PLL(CLK_GPLL_DIV8))
		sel = NCLK_NANDC_SEL_150M;
	else
		sel = NCLK_NANDC_SEL_100M;

	writel(FIELD_PREP_WM16(NCLK_NANDC_SEL_MASK, sel),
	       RK3538_CLKSEL_CON(33));

	return rk3538_nandc_get_rate(priv);
}

static ulong rk3538_uart_frac_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	ulong m, n, prate, reg;
	u32 con, sel;

	switch (clk_id) {
	case CLK_UART_FRAC_0:
		con = readl(RK3538_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_UART_FRAC_0_SRC_SEL_MASK, con);
		reg = 15;
		break;
	case CLK_UART_FRAC_1:
		con = readl(RK3538_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_UART_FRAC_1_SRC_SEL_MASK, con);
		reg = 16;
		break;
	case CLK_CM_FRAC_0:
		con = readl(RK3538_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_CM_FRAC_0_SRC_SEL_MASK, con);
		reg = 13;
		break;
	case CLK_CM_FRAC_1:
		con = readl(RK3538_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_CM_FRAC_1_SRC_SEL_MASK, con);
		reg = 14;
		break;
	case CLK_AUDIO_FRAC_0:
		con = readl(RK3538_CLKSEL_CON(3));
		sel = FIELD_GET(CLK_AUDIO_FRAC_0_SRC_SEL_MASK, con);
		reg = 17;
		break;
	case CLK_AUDIO_FRAC_1:
		con = readl(RK3538_CLKSEL_CON(3));
		sel = FIELD_GET(CLK_AUDIO_FRAC_1_SRC_SEL_MASK, con);
		reg = 18;
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_FRAC_SRC_SEL_GPLL)
		prate = RATE_PLL(PLL_GPLL);
	else if (sel == CLK_FRAC_SRC_SEL_CPLL)
		prate = RATE_PLL(PLL_CPLL);
	else
		prate = OSC_HZ;

	con = readl(RK3538_CLKSEL_CON(reg));
	m = FIELD_GET(CLK_FRAC_NUMERATOR_MASK, con);
	n = FIELD_GET(CLK_FRAC_DENOMINATOR_MASK, con);

	return prate * m / n;
}

static ulong rk3538_uart_frac_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				       ulong rate)
{
	ulong m, n, prate, reg;
	u32 sel, val;

	if (rate == OSC_HZ) {
		sel = CLK_FRAC_SRC_SEL_24M;
		prate = OSC_HZ;
	} else if ((RATE_PLL(PLL_CPLL) % rate) == 0) {
		sel = CLK_FRAC_SRC_SEL_CPLL;
		prate = RATE_PLL(PLL_CPLL);
	} else {
		sel = CLK_FRAC_SRC_SEL_GPLL;
		prate = RATE_PLL(PLL_GPLL);
	}

	rational_best_approximation(rate, prate,
				    GENMASK(16 - 1, 0),
				    GENMASK(16 - 1, 0),
				    &m, &n);

	if (m < 4 && m != 0) {
		if (n % 2 == 0)
			val = 1;
		else
			val = DIV_ROUND_UP(4, m);

		n *= val;
		m *= val;
		if (n > GENMASK(16 - 1, 0))
			n = GENMASK(16 - 1, 0);
	}

	switch (clk_id) {
	case CLK_UART_FRAC_0:
		writel(FIELD_PREP_WM16(CLK_UART_FRAC_0_SRC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(2));
		reg = 15;
		break;
	case CLK_UART_FRAC_1:
		writel(FIELD_PREP_WM16(CLK_UART_FRAC_1_SRC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(2));
		reg = 16;
		break;
	case CLK_CM_FRAC_0:
		writel(FIELD_PREP_WM16(CLK_CM_FRAC_0_SRC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(0));
		reg = 13;
		break;
	case CLK_CM_FRAC_1:
		writel(FIELD_PREP_WM16(CLK_CM_FRAC_1_SRC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(0));
		reg = 14;
		break;
	case CLK_AUDIO_FRAC_0:
		writel(FIELD_PREP_WM16(CLK_AUDIO_FRAC_0_SRC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(3));
		reg = 17;
		break;
	case CLK_AUDIO_FRAC_1:
		writel(FIELD_PREP_WM16(CLK_AUDIO_FRAC_1_SRC_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(3));
		reg = 18;
		break;
	default:
		return -ENOENT;
	}

	if (m && n) {
		writel(FIELD_PREP(CLK_FRAC_NUMERATOR_MASK, m) |
		       FIELD_PREP(CLK_FRAC_DENOMINATOR_MASK, n),
		       RK3538_CLKSEL_CON(reg));
	}

	return rk3538_uart_frac_get_rate(priv, clk_id);
}

static ulong rk3538_uart_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case SCLK_UART0:
		con = readl(RK3538_PMU_CLKSEL_CON(1));
		sel = FIELD_GET(SCLK_UART0_SEL_MASK, con);
		if (sel == SCLK_UART0_SEL_SRC)
			return rk3538_uart_get_rate(priv, SCLK_UART0_SRC);
		else
			return OSC_HZ;
	case SCLK_UART0_SRC:
		con = readl(RK3538_CLKSEL_CON(3));
		sel = FIELD_GET(SCLK_UART0_SRC_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART0_SRC_DIV_MASK, con);
		break;
	case SCLK_UART1:
		con = readl(RK3538_CLKSEL_CON(3));
		sel = FIELD_GET(SCLK_UART1_SEL_MASK, con);
		con = readl(RK3538_CLKSEL_CON(4));
		div = FIELD_GET(SCLK_UART1_DIV_MASK, con);
		break;
	case SCLK_UART2:
		con = readl(RK3538_CLKSEL_CON(4));
		sel = FIELD_GET(SCLK_UART2_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART2_DIV_MASK, con);
		break;
	case SCLK_UART3:
		con = readl(RK3538_CLKSEL_CON(5));
		sel = FIELD_GET(SCLK_UART3_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART3_DIV_MASK, con);
		break;
	case SCLK_UART4:
		con = readl(RK3538_CLKSEL_CON(5));
		sel = FIELD_GET(SCLK_UART4_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART4_DIV_MASK, con);
		break;
	case SCLK_UART5:
		con = readl(RK3538_CLKSEL_CON(6));
		sel = FIELD_GET(SCLK_UART5_SEL_MASK, con);
		div = FIELD_GET(SCLK_UART5_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == SCLK_UART_SRC_SEL_CM_FRAC_0)
		return DIV_TO_RATE(rk3538_uart_frac_get_rate(priv, CLK_CM_FRAC_0), div);
	else if (sel == SCLK_UART_SRC_SEL_CM_FRAC_1)
		return DIV_TO_RATE(rk3538_uart_frac_get_rate(priv, CLK_CM_FRAC_1), div);
	else if (sel == SCLK_UART_SRC_SEL_UART_FRAC_0)
		return DIV_TO_RATE(rk3538_uart_frac_get_rate(priv, CLK_UART_FRAC_0), div);
	else if (sel == SCLK_UART_SRC_SEL_UART_FRAC_1)
		return DIV_TO_RATE(rk3538_uart_frac_get_rate(priv, CLK_UART_FRAC_1), div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rk3538_uart_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, SCLK_UART1_DIV_MASK, 1))
		sel = SCLK_UART_SRC_SEL_24M;
	else if (RATE_TO_DIV(div, rk3538_uart_frac_get_rate(priv, CLK_CM_FRAC_0),
			     rate, SCLK_UART1_DIV_MASK, 1))
		sel = SCLK_UART_SRC_SEL_CM_FRAC_0;
	else if (RATE_TO_DIV(div, rk3538_uart_frac_get_rate(priv, CLK_CM_FRAC_1),
			     rate, SCLK_UART1_DIV_MASK, 1))
		sel = SCLK_UART_SRC_SEL_CM_FRAC_1;
	else if (RATE_TO_DIV(div, rk3538_uart_frac_get_rate(priv, CLK_UART_FRAC_0),
			     rate, SCLK_UART1_DIV_MASK, 1))
		sel = SCLK_UART_SRC_SEL_UART_FRAC_0;
	else if (RATE_TO_DIV(div, rk3538_uart_frac_get_rate(priv, CLK_UART_FRAC_1),
			     rate, SCLK_UART1_DIV_MASK, 1))
		sel = SCLK_UART_SRC_SEL_UART_FRAC_1;
	else if (RATE_TO_DIV_OSC(div, rate, SCLK_UART1_DIV_MASK, 0))
		sel = SCLK_UART_SRC_SEL_24M;
	else
		return -EINVAL;

	switch (clk_id) {
	case SCLK_UART0:
		rk3538_uart_set_rate(priv, SCLK_UART0_SRC, rate);
		writel(FIELD_PREP_WM16(SCLK_UART0_SEL_MASK, SCLK_UART0_SEL_SRC),
		       RK3538_PMU_CLKSEL_CON(1));
		break;
	case SCLK_UART0_SRC:
		writel(FIELD_PREP_WM16(SCLK_UART0_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART0_SRC_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(3));
		break;
	case SCLK_UART1:
		writel(FIELD_PREP_WM16(SCLK_UART1_SEL_MASK, sel),
		       RK3538_CLKSEL_CON(3));
		writel(FIELD_PREP_WM16(SCLK_UART1_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(4));
		break;
	case SCLK_UART2:
		writel(FIELD_PREP_WM16(SCLK_UART2_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART2_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(4));
		break;
	case SCLK_UART3:
		writel(FIELD_PREP_WM16(SCLK_UART3_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART3_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(5));
		break;
	case SCLK_UART4:
		writel(FIELD_PREP_WM16(SCLK_UART4_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART4_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(5));
		break;
	case SCLK_UART5:
		writel(FIELD_PREP_WM16(SCLK_UART5_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_UART5_DIV_MASK, div - 1),
		       RK3538_CLKSEL_CON(6));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_uart_get_rate(priv, clk_id);
}

static ulong rk3538_mac_get_rate(struct rk3538_clk_priv *priv, ulong clk_id)
{
	u32 con, div;

	switch (clk_id) {
	case CLK_RMII_MACPHY_CRU:
	case CLK_RMII_MACPHY_IO:
		return RATE_PLL(CLK_CPLL_DIV20);
	case ETH0_CLK_25M_OUT:
		con = readl(RK3538_PMU_CLKSEL_CON(0));
		div = FIELD_GET(ETH0_CLK_25M_OUT_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_CPLL, div);
	default:
		return -ENOENT;
	}
}

static ulong rk3538_mac_set_rate(struct rk3538_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div;

	switch (clk_id) {
	case CLK_RMII_MACPHY_CRU:
	case CLK_RMII_MACPHY_IO:
		break;
	case ETH0_CLK_25M_OUT:
		if (!RATE_TO_DIV_PLL(div, PLL_CPLL, rate, ETH0_CLK_25M_OUT_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(ETH0_CLK_25M_OUT_DIV_MASK, div - 1),
		       RK3538_PMU_CLKSEL_CON(0));
		break;
	default:
		return -ENOENT;
	}

	return rk3538_mac_get_rate(priv, clk_id);
}

static ulong rk3538_clk_get_rate(struct clk *clk)
{
	struct rk3538_clk_priv *priv = dev_get_priv(clk->dev);
	ulong rate = 0;

	switch (clk->id) {
	case PLL_CPLL:
	case PLL_GPLL:
	case PMU_100M_CLK:
	case CLK_CPLL_DIV20:
	case CLK_CPLL_DIV10:
	case CLK_GPLL_DIV8:
	case CLK_GPLL_DIV6:
	case CLK_CPLL_DIV4:
	case CLK_GPLL_DIV4:
		rate = rk3538_pll_get_rate(priv, clk->id);
		break;
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
		rate = rk3538_i2c_get_rate(priv, clk->id);
		break;
	case CLK_SPI0:
	case CLK_SPI1:
		rate = rk3538_spi_get_rate(priv, clk->id);
		break;
	case CLK_PWM0:
	case CLK_PWM1:
		rate = rk3538_pwm_get_rate(priv, clk->id);
		break;
	case CLK_SARADC:
	case CLK_TSADC:
	case CLK_TSADC_PHYCTRL:
		rate = rk3538_adc_get_rate(priv, clk->id);
		break;
	case NCLK_NANDC:
		rate = rk3538_nandc_get_rate(priv);
		break;
	case CCLK_SDMMC0:
	case CCLK_SDMMC1:
	case CCLK_SDIO:
	case CCLK_EMMC:
	case BCLK_EMMC:
	case SCLK_2X_FSPI:
		rate = rk3538_mmc_get_rate(priv, clk->id);
		break;
	case SCLK_UART0_SRC:
	case SCLK_UART0:
	case SCLK_UART1:
	case SCLK_UART2:
	case SCLK_UART3:
	case SCLK_UART4:
	case SCLK_UART5:
		rate = rk3538_uart_get_rate(priv, clk->id);
		break;
	case ACLK_BUS_ROOT:
	case HCLK_BUS_ROOT:
	case PCLK_BUS_ROOT:
	case PCLK_TOP_ROOT:
		rate = rk3538_bus_get_rate(priv, clk->id);
		break;
	case CLK_AUDIO_FRAC_0:
	case CLK_AUDIO_FRAC_1:
	case CLK_CM_FRAC_0:
	case CLK_CM_FRAC_1:
	case CLK_UART_FRAC_0:
	case CLK_UART_FRAC_1:
		rate = rk3538_uart_frac_get_rate(priv, clk->id);
		break;
	case CLK_RMII_MACPHY_CRU:
	case CLK_RMII_MACPHY_IO:
	case ETH0_CLK_25M_OUT:
		rate = rk3538_mac_get_rate(priv, clk->id);
		break;
	case CLK_REF_USB2OTG:
	case TCLK_WDT:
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

static ulong rk3538_clk_set_rate(struct clk *clk, ulong rate)
{
	struct rk3538_clk_priv *priv = dev_get_priv(clk->dev);
	ulong ret = 0;

	switch (clk->id) {
	case PLL_CPLL:
	case PLL_GPLL:
	case PMU_100M_CLK:
	case CLK_CPLL_DIV20:
	case CLK_CPLL_DIV10:
	case CLK_GPLL_DIV8:
	case CLK_GPLL_DIV6:
	case CLK_CPLL_DIV4:
	case CLK_GPLL_DIV4:
		ret = rk3538_pll_set_rate(priv, clk->id, rate);
		break;
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C5:
		ret = rk3538_i2c_set_rate(priv, clk->id, rate);
		break;
	case CLK_SPI0:
	case CLK_SPI1:
		ret = rk3538_spi_set_rate(priv, clk->id, rate);
		break;
	case CLK_PWM0:
	case CLK_PWM1:
		ret = rk3538_pwm_set_rate(priv, clk->id, rate);
		break;
	case CLK_SARADC:
	case CLK_TSADC:
	case CLK_TSADC_PHYCTRL:
		ret = rk3538_adc_set_rate(priv, clk->id, rate);
		break;
	case NCLK_NANDC:
		ret = rk3538_nandc_set_rate(priv, rate);
		break;
	case CCLK_SDMMC0:
	case CCLK_SDMMC1:
	case CCLK_SDIO:
	case CCLK_EMMC:
	case BCLK_EMMC:
	case SCLK_2X_FSPI:
		ret = rk3538_mmc_set_rate(priv, clk->id, rate);
		break;
	case SCLK_UART0_SRC:
	case SCLK_UART0:
	case SCLK_UART1:
	case SCLK_UART2:
	case SCLK_UART3:
	case SCLK_UART4:
	case SCLK_UART5:
		ret = rk3538_uart_set_rate(priv, clk->id, rate);
		break;
	case ACLK_BUS_ROOT:
	case HCLK_BUS_ROOT:
	case PCLK_BUS_ROOT:
	case PCLK_TOP_ROOT:
		ret = rk3538_bus_set_rate(priv, clk->id, rate);
		break;
	case CLK_AUDIO_FRAC_0:
	case CLK_AUDIO_FRAC_1:
	case CLK_CM_FRAC_0:
	case CLK_CM_FRAC_1:
	case CLK_UART_FRAC_0:
	case CLK_UART_FRAC_1:
		ret = rk3538_uart_frac_set_rate(priv, clk->id, rate);
		break;
	case CLK_RMII_MACPHY_CRU:
	case CLK_RMII_MACPHY_IO:
	case ETH0_CLK_25M_OUT:
		ret = rk3538_mac_set_rate(priv, clk->id, rate);
		break;
	case CLK_REF_USB2OTG:
	case TCLK_WDT:
		ret = OSC_HZ;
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

static const struct clk_ops rk3538_clk_ops = {
	.get_rate = rk3538_clk_get_rate,
	.set_rate = rk3538_clk_set_rate,
};

static int rk3538_clk_probe(struct udevice *dev)
{
	void * const spmucru_base = (void *)RK3538_SPMUCRU_BASE;
	struct rk3538_clk_priv *priv = dev_get_priv(dev);

	/* Change SPLL from using reset default 600 MHz to 900 MHz */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		rockchip_pll_set_rate(&rk3538_pll_clks[SPLL],
				      spmucru_base, SPLL, SPLL_HZ);

	/*
	 * Change CORE PLL from using reset default 1 (0) to 2 (1) as divider,
	 * to keep 594 MHz rate after the GPLL rate is changed
	 */
	writel(FIELD_PREP_WM16(CLK_CORE_PLL_SEL_MASK, CLK_CORE_PLL_SEL_GPLL) |
	       FIELD_PREP_WM16(CLK_CORE_PLL_DIV_MASK, 1),
	       RK3538_CLKSEL_CON(19));

	/* Change CPLL from using reset default 24 MHz to 1 GHz */
	if (priv->cpll_hz != CPLL_HZ)
		rk3538_pll_set_rate(priv, PLL_CPLL, CPLL_HZ);

	/* Change GPLL from using reset default 594 MHz to 1188 MHz */
	if (priv->gpll_hz != GPLL_HZ)
		rk3538_pll_set_rate(priv, PLL_GPLL, GPLL_HZ);

	// FIXME: use SCMI to set ARMCLK01 and ARMCLK23 rate ?

	return 0;
}

static int rk3538_clk_bind(struct udevice *dev)
{
	int ret;

	/* Ensure clocks are initialized after bind in SPL build */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		dev_or_flags(dev, DM_FLAG_PROBE_AFTER_BIND);

	/* The sysreset driver does not have a device node, so bind it here */
	ret = rockchip_sysreset_bind(dev, RK3538_CRU_BASE, RK3538_GLB_RST_ST,
				     RK3538_GLB_SRST_FST, RK3538_GLB_SRST_SND);
	if (ret)
		log_debug("Warning: sysreset bind failed: ret=%d\n", ret);

	if (!CONFIG_IS_ENABLED(RESET_ROCKCHIP))
		return 0;

	ret = rk3538_reset_bind_lut(dev, RK3538_SOFTRST_CON00, 147457);
	if (ret)
		log_debug("Warning: software reset bind failed: ret=%d\n", ret);

	return 0;
}

static const struct udevice_id rk3538_clk_ids[] = {
	{ .compatible = "rockchip,rk3538-cru" },
	{ }
};

U_BOOT_DRIVER(rockchip_rk3538_cru) = {
	.name		= "rockchip_rk3538_cru",
	.id		= UCLASS_CLK,
	.of_match	= rk3538_clk_ids,
	.priv_auto	= sizeof(struct rk3538_clk_priv),
	.ops		= &rk3538_clk_ops,
	.bind		= rk3538_clk_bind,
	.probe		= rk3538_clk_probe,
};
