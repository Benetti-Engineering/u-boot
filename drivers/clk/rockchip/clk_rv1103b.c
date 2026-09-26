// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2021 Rockchip Electronics Co., Ltd.
 * Author: Elaine Zhang <zhangqing@rock-chips.com>
 */

#define LOG_CATEGORY UCLASS_CLK

#include <clk-uclass.h>
#include <asm/arch-rockchip/clock.h>
#include <asm/arch-rockchip/cru_rv1103b.h>
#include <asm/io.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dt-bindings/clock/rockchip,rv1103b-cru.h>
#include <linux/hw_bitfield.h>

#define RATE_PLL(_clk_id)		rv1103b_pll_get_rate(priv, _clk_id)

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

static struct rockchip_pll_rate_table rv1103b_pll_rates[] = {
	/* _mhz, _refdiv, _fbdiv, _postdiv1, _postdiv2, _dsmpd, _frac */
	RK3036_PLL_RATE(1200000000, 1, 100, 2, 1, 1, 0),
	RK3036_PLL_RATE(1188000000, 1, 99, 2, 1, 1, 0),
	RK3036_PLL_RATE(1000000000, 3, 250, 2, 1, 1, 0),
	RK3036_PLL_RATE(594000000, 2, 99, 2, 1, 1, 0),
	{ /* sentinel */ },
};

static struct rockchip_pll_clock rv1103b_pll_clks[] = {
	[DPLL] = PLL(pll_rk3328, PLL_DPLL, RV1103B_DPLL_CON(0),
		     RV1103B_MODE_CON, 0, 10, 0, NULL),
	[GPLL] = PLL(pll_rk3328, PLL_GPLL, RV1103B_GPLL_CON(0),
		     RV1103B_MODE_CON, 0, 10, 0, rv1103b_pll_rates),
};

static ulong rv1103b_pll_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	void * const cru_base = (void *)RV1103B_TOPCRU_BASE;
	u32 con, div;

	switch (clk_id) {
	case PLL_DPLL:
		return rockchip_pll_get_rate(&rv1103b_pll_clks[DPLL],
					     cru_base, DPLL);
	case PLL_GPLL:
		if (!priv->gpll_hz)
			priv->gpll_hz = rockchip_pll_get_rate(&rv1103b_pll_clks[GPLL],
							      cru_base, GPLL);
		return priv->gpll_hz;
	case CLK_GPLL_DIV24:
		con = readl(RV1103B_CLKSEL_CON(0));
		div = FIELD_GET(CLK_GPLL_DIV24_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV12:
		con = readl(RV1103B_CLKSEL_CON(0));
		div = FIELD_GET(CLK_GPLL_DIV12_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV6:
		con = readl(RV1103B_CLKSEL_CON(1));
		div = FIELD_GET(CLK_GPLL_DIV6_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV4:
		con = readl(RV1103B_CLKSEL_CON(1));
		div = FIELD_GET(CLK_GPLL_DIV4_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV3:
		con = readl(RV1103B_CLKSEL_CON(2));
		div = FIELD_GET(CLK_GPLL_DIV3_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_GPLL_DIV2:
		con = readl(RV1103B_CLKSEL_CON(2));
		div = FIELD_GET(CLK_GPLL_DIV2_DIV_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	default:
		return -ENOENT;
	}
}

static ulong rv1103b_pll_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	void * const cru_base = (void *)RV1103B_TOPCRU_BASE;
	u32 div;

	switch (clk_id) {
	case PLL_DPLL:
		break;
	case PLL_GPLL:
		rockchip_pll_set_rate(&rv1103b_pll_clks[GPLL],
				      cru_base, GPLL, rate);
		priv->gpll_hz = 0;
		break;
	case CLK_GPLL_DIV24:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV24_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV24_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(0));
		break;
	case CLK_GPLL_DIV12:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV12_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV12_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(0));
		break;
	case CLK_GPLL_DIV6:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV6_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV6_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(1));
		break;
	case CLK_GPLL_DIV4:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV4_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV4_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(1));
		break;
	case CLK_GPLL_DIV3:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV3_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV3_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(2));
		break;
	case CLK_GPLL_DIV2:
		if (!RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_GPLL_DIV2_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GPLL_DIV2_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(2));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_pll_get_rate(priv, clk_id);
}

static ulong rv1103b_mmc_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CCLK_EMMC:
		con = readl(RV1103B_CLKSEL_CON(31));
		sel = FIELD_GET(CCLK_EMMC_SEL_MASK, con);
		div = FIELD_GET(CCLK_EMMC_DIV_MASK, con);
		break;
	case CCLK_SDMMC0:
		con = readl(RV1103B_CLKSEL_CON(32));
		sel = FIELD_GET(CCLK_SDMMC_SEL_MASK, con);
		div = FIELD_GET(CCLK_SDMMC_DIV_MASK, con);
		break;
	case CCLK_SDMMC1:
		con = readl(RV1103B_CLKSEL_CON(36));
		sel = FIELD_GET(CCLK_SDMMC_SEL_MASK, con);
		div = FIELD_GET(CCLK_SDMMC_DIV_MASK, con);
		break;
	case SCLK_SFC_2X:
		con = readl(RV1103B_CLKSEL_CON(33));
		sel = FIELD_GET(SCLK_SFC_2X_SEL_MASK, con);
		div = FIELD_GET(SCLK_SFC_2X_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_MMC_SEL_GPLL)
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1103b_mmc_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, CCLK_EMMC_DIV_MASK, 1))
		sel = CLK_MMC_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CCLK_EMMC_DIV_MASK, 0))
		sel = CLK_MMC_SEL_GPLL;
	else
		return -EINVAL;

	switch (clk_id) {
	case CCLK_EMMC:
		writel(FIELD_PREP_WM16(CCLK_EMMC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_EMMC_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(31));
		break;
	case CCLK_SDMMC0:
		writel(FIELD_PREP_WM16(CCLK_SDMMC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SDMMC_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(32));
		break;
	case CCLK_SDMMC1:
		writel(FIELD_PREP_WM16(CCLK_SDMMC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SDMMC_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(36));
		break;
	case SCLK_SFC_2X:
		writel(FIELD_PREP_WM16(SCLK_SFC_2X_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_SFC_2X_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(33));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_mmc_get_rate(priv, clk_id);
}

static ulong rv1103b_i2c_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_I2C0:
	case CLK_I2C_PMU:
		con = readl(RV1103B_CLKSEL_CON(34));
		sel = FIELD_GET(CLK_I2C_PMU_SEL_MASK, con);
		if (sel == CLK_I2C_PMU_SEL_100M)
			return RATE_PLL(CLK_GPLL_DIV12);
		else
			return OSC_HZ;
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C_PERI:
		con = readl(RV1103B_CLKSEL_CON(34));
		sel = FIELD_GET(CLK_I2C_PERI_SEL_MASK, con);
		if (sel == CLK_I2C_PERI_SEL_200M)
			return RATE_PLL(CLK_GPLL_DIV6);
		else
			return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rv1103b_i2c_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	switch (clk_id) {
	case CLK_I2C0:
	case CLK_I2C_PMU:
		if (rate >= RATE_PLL(CLK_GPLL_DIV12))
			sel = CLK_I2C_PMU_SEL_100M;
		else
			sel = CLK_I2C_PMU_SEL_24M;
		writel(FIELD_PREP_WM16(CLK_I2C_PMU_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(34));
		break;
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C_PERI:
		if (rate >= RATE_PLL(CLK_GPLL_DIV6))
			sel = CLK_I2C_PERI_SEL_200M;
		else
			sel = CLK_I2C_PERI_SEL_24M;
		writel(FIELD_PREP_WM16(CLK_I2C_PERI_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(34));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_i2c_get_rate(priv, clk_id);
}

static ulong rv1103b_spi_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_SPI0:
		con = readl(RV1103B_CLKSEL_CON(34));
		sel = FIELD_GET(CLK_SPI0_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_SPI0_SEL_200M)
		return RATE_PLL(CLK_GPLL_DIV6);
	else if (sel == CLK_SPI0_SEL_100M)
		return RATE_PLL(CLK_GPLL_DIV12);
	else if (sel == CLK_SPI0_SEL_50M)
		return RATE_PLL(CLK_GPLL_DIV24);
	else
		return OSC_HZ;
}

static ulong rv1103b_spi_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_GPLL_DIV6))
		sel = CLK_SPI0_SEL_200M;
	else if (rate >= RATE_PLL(CLK_GPLL_DIV12))
		sel = CLK_SPI0_SEL_100M;
	else if (rate >= RATE_PLL(CLK_GPLL_DIV24))
		sel = CLK_SPI0_SEL_50M;
	else
		sel = CLK_SPI0_SEL_24M;

	switch (clk_id) {
	case CLK_SPI0:
		writel(FIELD_PREP_WM16(CLK_SPI0_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(34));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_spi_get_rate(priv, clk_id);
}

static ulong rv1103b_pwm_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_PWM0:
	case CLK_PWM0_SRC:
		con = readl(RV1103B_CLKSEL_CON(34));
		sel = FIELD_GET(CLK_PWM0_SEL_MASK, con);
		break;
	case CLK_PWM1:
		con = readl(RV1103B_CLKSEL_CON(34));
		sel = FIELD_GET(CLK_PWM1_SEL_MASK, con);
		break;
	case CLK_PWM2:
		con = readl(RV1103B_CLKSEL_CON(34));
		sel = FIELD_GET(CLK_PWM2_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_PWM_SEL_100M)
		return RATE_PLL(CLK_GPLL_DIV12);
	else
		return OSC_HZ;
}

static ulong rv1103b_pwm_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_GPLL_DIV12))
		sel = CLK_PWM_SEL_100M;
	else
		sel = CLK_PWM_SEL_24M;

	switch (clk_id) {
	case CLK_PWM0:
	case CLK_PWM0_SRC:
		writel(FIELD_PREP_WM16(CLK_PWM0_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(34));
		break;
	case CLK_PWM1:
		writel(FIELD_PREP_WM16(CLK_PWM1_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(34));
		break;
	case CLK_PWM2:
		writel(FIELD_PREP_WM16(CLK_PWM2_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(34));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_pwm_get_rate(priv, clk_id);
}

static ulong rv1103b_adc_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	u32 con, div;

	switch (clk_id) {
	case CLK_SARADC:
		con = readl(RV1103B_PERI_CLKSEL_CON(1));
		div = FIELD_GET(CLK_SARADC_DIV_MASK, con);
		return DIV_TO_RATE_OSC(div);
	case CLK_TSADC_TSEN:
		con = readl(RV1103B_PERI_CLKSEL_CON(0));
		div = FIELD_GET(CLK_TSADC_TSEN_DIV_MASK, con);
		return DIV_TO_RATE_OSC(div);
	case CLK_TSADC:
		con = readl(RV1103B_PERI_CLKSEL_CON(0));
		div = FIELD_GET(CLK_TSADC_DIV_MASK, con);
		return DIV_TO_RATE_OSC(div);
	default:
		return -ENOENT;
	}
}

static ulong rv1103b_adc_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 div;

	switch (clk_id) {
	case CLK_SARADC:
		if (!RATE_TO_DIV_OSC(div, rate, CLK_SARADC_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_SARADC_DIV_MASK, div - 1),
		       RV1103B_PERI_CLKSEL_CON(1));
		break;
	case CLK_TSADC_TSEN:
		if (!RATE_TO_DIV_OSC(div, rate, CLK_TSADC_TSEN_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_TSADC_TSEN_DIV_MASK, div - 1),
		       RV1103B_PERI_CLKSEL_CON(0));
		break;
	case CLK_TSADC:
		if (!RATE_TO_DIV_OSC(div, rate, CLK_TSADC_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_TSADC_DIV_MASK, div - 1),
		       RV1103B_PERI_CLKSEL_CON(0));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_adc_get_rate(priv, clk_id);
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

static ulong rv1103b_uart_get_rate(struct rv1103b_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;
	ulong m, n;

	switch (clk_id) {
	case SCLK_UART0:
		con = readl(RV1103B_CLKSEL_CON(32));
		sel = FIELD_GET(CLK_UART0_SEL_MASK, con);
		con = readl(RV1103B_CLKSEL_CON(5));
		div = FIELD_GET(CLK_UART0_SRC_DIV_MASK, con);
		con = readl(RV1103B_CLKSEL_CON(10));
		break;
	case SCLK_UART1:
		con = readl(RV1103B_CLKSEL_CON(32));
		sel = FIELD_GET(CLK_UART1_SEL_MASK, con);
		con = readl(RV1103B_CLKSEL_CON(5));
		div = FIELD_GET(CLK_UART1_SRC_DIV_MASK, con);
		con = readl(RV1103B_CLKSEL_CON(11));
		break;
	case SCLK_UART2:
		con = readl(RV1103B_CLKSEL_CON(32));
		sel = FIELD_GET(CLK_UART2_SEL_MASK, con);
		con = readl(RV1103B_CLKSEL_CON(5));
		div = FIELD_GET(CLK_UART2_SRC_DIV_MASK, con);
		con = readl(RV1103B_CLKSEL_CON(12));
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_UART_SEL_SRC) {
		return DIV_TO_RATE_PLL(PLL_GPLL, div);
	} else if (sel == CLK_UART_SEL_FRAC) {
		m = FIELD_GET(CLK_UART_FRAC_NUMERATOR_MASK, con);
		n = FIELD_GET(CLK_UART_FRAC_DENOMINATOR_MASK, con);
		return DIV_TO_RATE_PLL(PLL_GPLL, div) * m / n;
	} else {
		return OSC_HZ;
	}
}

static ulong rv1103b_uart_set_rate(struct rv1103b_clk_priv *priv, ulong clk_id,
				   ulong rate)
{
	ulong m = 0, n = 0;
	u32 div, sel;

	if (rate == OSC_HZ) {
		sel = CLK_UART_SEL_24M;
		div = 2;
	} else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_UART0_SRC_DIV_MASK, 1)) {
		sel = CLK_UART_SEL_SRC;
	} else {
		sel = CLK_UART_SEL_FRAC;
		div = 2;
		rational_best_approximation(rate, RATE_PLL(PLL_GPLL) / div,
					    GENMASK(16 - 1, 0),
					    GENMASK(16 - 1, 0),
					    &m, &n);
	}

	switch (clk_id) {
	case SCLK_UART0:
		writel(FIELD_PREP(CLK_UART0_SRC_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(5));
		writel(FIELD_PREP(CLK_UART0_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(32));
		if (m && n)
			writel(FIELD_PREP(CLK_UART_FRAC_NUMERATOR_MASK, m) |
			       FIELD_PREP(CLK_UART_FRAC_DENOMINATOR_MASK, n),
			       RV1103B_CLKSEL_CON(10));
		break;
	case SCLK_UART1:
		writel(FIELD_PREP(CLK_UART1_SRC_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(5));
		writel(FIELD_PREP(CLK_UART1_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(32));
		if (m && n)
			writel(FIELD_PREP(CLK_UART_FRAC_NUMERATOR_MASK, m) |
			       FIELD_PREP(CLK_UART_FRAC_DENOMINATOR_MASK, n),
			       RV1103B_CLKSEL_CON(11));
		break;
	case SCLK_UART2:
		writel(FIELD_PREP(CLK_UART2_SRC_DIV_MASK, div - 1),
		       RV1103B_CLKSEL_CON(5));
		writel(FIELD_PREP(CLK_UART2_SEL_MASK, sel),
		       RV1103B_CLKSEL_CON(32));
		if (m && n)
			writel(FIELD_PREP(CLK_UART_FRAC_NUMERATOR_MASK, m) |
			       FIELD_PREP(CLK_UART_FRAC_DENOMINATOR_MASK, n),
			       RV1103B_CLKSEL_CON(12));
		break;
	default:
		return -ENOENT;
	}

	return rv1103b_uart_get_rate(priv, clk_id);
}

static ulong rv1103b_clk_get_rate(struct clk *clk)
{
	struct rv1103b_clk_priv *priv = dev_get_priv(clk->dev);
	ulong rate = 0;

	switch (clk->id) {
	case PLL_DPLL:
	case PLL_GPLL:
	case CLK_GPLL_DIV24:
	case CLK_GPLL_DIV12:
	case CLK_GPLL_DIV6:
	case CLK_GPLL_DIV4:
	case CLK_GPLL_DIV3:
	case CLK_GPLL_DIV2:
		rate = rv1103b_pll_get_rate(priv, clk->id);
		break;
	case CCLK_EMMC:
	case CCLK_SDMMC0:
	case CCLK_SDMMC1:
	case SCLK_SFC_2X:
		rate = rv1103b_mmc_get_rate(priv, clk->id);
		break;
	case CLK_I2C0:
	case CLK_I2C_PMU:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C_PERI:
		rate = rv1103b_i2c_get_rate(priv, clk->id);
		break;
	case CLK_SPI0:
		rate = rv1103b_spi_get_rate(priv, clk->id);
		break;
	case CLK_PWM0:
	case CLK_PWM0_SRC:
	case CLK_PWM1:
	case CLK_PWM2:
		rate = rv1103b_pwm_get_rate(priv, clk->id);
		break;
	case CLK_SARADC:
	case CLK_TSADC_TSEN:
	case CLK_TSADC:
		rate = rv1103b_adc_get_rate(priv, clk->id);
		break;
	case SCLK_UART0:
	case SCLK_UART1:
	case SCLK_UART2:
		rate = rv1103b_uart_get_rate(priv, clk->id);
		break;
	case CLK_REF_USBOTG:
	case TCLK_WDT_NS:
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

static ulong rv1103b_clk_set_rate(struct clk *clk, ulong rate)
{
	struct rv1103b_clk_priv *priv = dev_get_priv(clk->dev);
	ulong ret = 0;

	switch (clk->id) {
	case PLL_GPLL:
	case CLK_GPLL_DIV24:
	case CLK_GPLL_DIV12:
	case CLK_GPLL_DIV6:
	case CLK_GPLL_DIV4:
	case CLK_GPLL_DIV3:
	case CLK_GPLL_DIV2:
		ret = rv1103b_pll_set_rate(priv, clk->id, rate);
		break;
	case CCLK_EMMC:
	case CCLK_SDMMC0:
	case CCLK_SDMMC1:
	case SCLK_SFC_2X:
		ret = rv1103b_mmc_set_rate(priv, clk->id, rate);
		break;
	case CLK_I2C0:
	case CLK_I2C_PMU:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
	case CLK_I2C_PERI:
		ret = rv1103b_i2c_set_rate(priv, clk->id, rate);
		break;
	case CLK_SPI0:
		ret = rv1103b_spi_set_rate(priv, clk->id, rate);
		break;
	case CLK_PWM0:
	case CLK_PWM0_SRC:
	case CLK_PWM1:
	case CLK_PWM2:
		ret = rv1103b_pwm_set_rate(priv, clk->id, rate);
		break;
	case CLK_SARADC:
	case CLK_TSADC_TSEN:
	case CLK_TSADC:
		ret = rv1103b_adc_set_rate(priv, clk->id, rate);
		break;
	case SCLK_UART0:
	case SCLK_UART1:
	case SCLK_UART2:
		ret = rv1103b_uart_set_rate(priv, clk->id, rate);
		break;
	case CLK_REF_USBOTG:
	case TCLK_WDT_NS:
		ret = OSC_HZ;
		break;
	/* Might occur in cru assigned-clocks, can be ignored here */
	case CLK_GPLL_DIV2P5:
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

static const struct clk_ops rv1103b_clk_ops = {
	.get_rate = rv1103b_clk_get_rate,
	.set_rate = rv1103b_clk_set_rate,
};

static int rv1103b_clk_probe(struct udevice *dev)
{
	struct rv1103b_clk_priv *priv = dev_get_priv(dev);

	/*
	 * Change LSCLK_PERI_SRC from using reset default GPLL/4 (297 MHz) to
	 * GPLL/6 (198 MHz) as source
	 */
	writel(FIELD_PREP_WM16(LSCLK_PERI_SRC_SEL_MASK, LSCLK_PERI_SRC_SEL_200M),
	       RV1103B_CLKSEL_CON(31));

	/*
	 * Change CORE PLL from using reset default 1 (0) to 2 (1) as divider,
	 * to keep 594 MHz rate after the GPLL rate is changed
	 */
	writel(FIELD_PREP_WM16(CLK_CORE_GPLL_SEL_MASK, CLK_CORE_GPLL_SEL_GPLL) |
	       FIELD_PREP_WM16(CLK_CORE_GPLL_DIV_MASK, 1),
	       RV1103B_CLKSEL_CON(37));

	/* Change GPLL from using reset default 594 MHz to 1188 MHz */
	if (priv->gpll_hz != GPLL_HZ)
		rv1103b_pll_set_rate(priv, PLL_GPLL, GPLL_HZ);

	return 0;
}

static int rv1103b_clk_bind(struct udevice *dev)
{
	int ret;

	/* Ensure clocks are initialized after bind in SPL build */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		dev_or_flags(dev, DM_FLAG_PROBE_AFTER_BIND);

	/* The sysreset driver does not have a device node, so bind it here */
	ret = rockchip_sysreset_bind(dev, RV1103B_TOPCRU_BASE, RV1103B_GLB_RST_ST,
				     RV1103B_GLB_SRST_FST, RV1103B_GLB_SRST_SND);
	if (ret)
		log_debug("Warning: sysreset bind failed: ret=%d\n", ret);

	if (!CONFIG_IS_ENABLED(RESET_ROCKCHIP))
		return 0;

	ret = rv1103b_reset_bind_lut(dev, RV1103B_PERI_SOFTRST_CON00, 524294);
	if (ret)
		log_debug("Warning: software reset bind failed: ret=%d\n", ret);

	return 0;
}

static const struct udevice_id rv1103b_clk_ids[] = {
	{ .compatible = "rockchip,rv1103b-cru" },
	{ }
};

U_BOOT_DRIVER(rockchip_rv1103b_cru) = {
	.name		= "rockchip_rv1103b_cru",
	.id		= UCLASS_CLK,
	.of_match	= rv1103b_clk_ids,
	.priv_auto	= sizeof(struct rv1103b_clk_priv),
	.ops		= &rv1103b_clk_ops,
	.bind		= rv1103b_clk_bind,
	.probe		= rv1103b_clk_probe,
};
