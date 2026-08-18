// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (c) 2021 Rockchip Electronics Co., Ltd.
 * Author: Elaine Zhang <zhangqing@rock-chips.com>
 */

#define LOG_CATEGORY UCLASS_CLK

#include <clk-uclass.h>
#include <asm/arch-rockchip/clock.h>
#include <asm/arch-rockchip/cru_rv1106.h>
#include <asm/io.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dt-bindings/clock/rockchip,rv1106-cru.h>
#include <linux/hw_bitfield.h>

#define RATE_PLL(_clk_id)		rv1106_pll_get_rate(priv, _clk_id)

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

static struct rockchip_pll_rate_table rv1106_pll_rates[] = {
	/* _mhz, _refdiv, _fbdiv, _postdiv1, _postdiv2, _dsmpd, _frac */
	RK3036_PLL_RATE(1188000000, 1, 99, 2, 1, 1, 0),
	RK3036_PLL_RATE(1104000000, 1, 92, 2, 1, 1, 0),
	RK3036_PLL_RATE(1008000000, 1, 84, 2, 1, 1, 0),
	RK3036_PLL_RATE(1000000000, 3, 250, 2, 1, 1, 0),
	RK3036_PLL_RATE(816000000, 1, 68, 2, 1, 1, 0),
	RK3036_PLL_RATE(600000000, 1, 100, 4, 1, 1, 0),
	RK3036_PLL_RATE(594000000, 1, 99, 4, 1, 1, 0),
	{ /* sentinel */ },
};

static struct rockchip_pll_clock rv1106_pll_clks[] = {
	[APLL] = PLL(pll_rk3328, PLL_APLL, RV1106_APLL_CON(0),
		     RV1106_MODE_CON, 0, 10, 0, rv1106_pll_rates),
	[CPLL] = PLL(pll_rk3328, PLL_CPLL, RV1106_CPLL_CON(0),
		     RV1106_MODE_CON, 2, 10, 0, rv1106_pll_rates),
	[DPLL] = PLL(pll_rk3328, PLL_DPLL, RV1106_DPLL_CON(0),
		     RV1106_SUBDDR_MODE_CON, 0, 10, 0, NULL),
	[GPLL] = PLL(pll_rk3328, PLL_GPLL, RV1106_GPLL_CON(0),
		     RV1106_MODE_CON, 4, 10, 0, rv1106_pll_rates),
};

static ulong rv1106_pll_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	void * const cru_base = (void *)RV1106_CRU_BASE;
	u32 con, div, sel;

	switch (clk_id) {
	case ARMCLK:
	case PLL_APLL:
		return rockchip_pll_get_rate(&rv1106_pll_clks[APLL],
					     cru_base, APLL);
	case PLL_CPLL:
		if (!priv->cpll_hz)
			priv->cpll_hz = rockchip_pll_get_rate(&rv1106_pll_clks[CPLL],
							      cru_base, CPLL);
		return priv->cpll_hz;
	case PLL_DPLL:
		return rockchip_pll_get_rate(&rv1106_pll_clks[DPLL],
					     cru_base, DPLL);
	case PLL_GPLL:
		if (!priv->gpll_hz)
			priv->gpll_hz = rockchip_pll_get_rate(&rv1106_pll_clks[GPLL],
							      cru_base, GPLL);
		return priv->gpll_hz;
	case CLK_50M_SRC:
		con = readl(RV1106_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_50M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_50M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_100M_SRC:
		con = readl(RV1106_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_100M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_100M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_150M_SRC:
		con = readl(RV1106_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_150M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_150M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_200M_SRC:
		con = readl(RV1106_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_200M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_200M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_250M_SRC:
		con = readl(RV1106_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_250M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_250M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_300M_SRC:
		con = readl(RV1106_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_300M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_300M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_400M_SRC:
		con = readl(RV1106_CLKSEL_CON(3));
		sel = FIELD_GET(CLK_400M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_400M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_500M_SRC:
		con = readl(RV1106_CLKSEL_CON(4));
		sel = FIELD_GET(CLK_500M_SRC_SEL_MASK, con);
		div = FIELD_GET(CLK_500M_SRC_DIV_MASK, con);
		if (sel == CLK_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, div);
	case CLK_100M_PMU:
		con = readl(RV1106_PMU_CLKSEL_CON(0));
		div = FIELD_GET(CLK_100M_PMU_DIV_MASK, con);
		return DIV_TO_RATE_PLL(CLK_200M_SRC, div);
	default:
		return -ENOENT;
	}
}

static ulong rv1106_pll_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	void * const cru_base = (void *)RV1106_CRU_BASE;
	u32 div, sel;

	switch (clk_id) {
	case ARMCLK:
	case PLL_APLL:
		rockchip_pll_set_rate(&rv1106_pll_clks[APLL],
				      cru_base, APLL, rate);
		break;
	case PLL_DPLL:
		break;
	case PLL_CPLL:
		rockchip_pll_set_rate(&rv1106_pll_clks[CPLL],
				      cru_base, CPLL, rate);
		priv->cpll_hz = 0;
		break;
	case PLL_GPLL:
		rockchip_pll_set_rate(&rv1106_pll_clks[GPLL],
				      cru_base, GPLL, rate);
		priv->gpll_hz = 0;
		break;
	case CLK_50M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_50M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_50M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_50M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_50M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(0));
		break;
	case CLK_100M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_100M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_100M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_100M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_100M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(0));
		break;
	case CLK_150M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_150M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_150M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_150M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_150M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(1));
		break;
	case CLK_200M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_200M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_200M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_200M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_200M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(1));
		break;
	case CLK_250M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_250M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_250M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_250M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_250M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(2));
		break;
	case CLK_300M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_300M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_300M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_300M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_300M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(2));
		break;
	case CLK_400M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_400M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_400M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_400M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_400M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(3));
		break;
	case CLK_500M_SRC:
		if (RATE_TO_DIV_PLL(div, PLL_CPLL, rate, CLK_500M_SRC_DIV_MASK, 1))
			sel = CLK_SRC_SEL_CPLL;
		else if (RATE_TO_DIV_PLL(div, PLL_GPLL, rate, CLK_500M_SRC_DIV_MASK, 0))
			sel = CLK_SRC_SEL_GPLL;
		else
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_500M_SRC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CLK_500M_SRC_DIV_MASK, div - 1),
		       RV1106_CLKSEL_CON(4));
		break;
	case CLK_100M_PMU:
		if (!RATE_TO_DIV_PLL(div, CLK_200M_SRC, rate, CLK_100M_PMU_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_100M_PMU_DIV_MASK, div - 1),
		       RV1106_PMU_CLKSEL_CON(0));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_pll_get_rate(priv, clk_id);
}

static ulong rv1106_peri_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case ACLK_PERI_ROOT:
		con = readl(RV1106_PERI_CLKSEL_CON(1));
		sel = FIELD_GET(ACLK_PERI_ROOT_SEL_MASK, con);
		if (sel == ACLK_PERI_ROOT_SEL_400M)
			return RATE_PLL(CLK_400M_SRC);
		else if (sel == ACLK_PERI_ROOT_SEL_200M)
			return RATE_PLL(CLK_200M_SRC);
		else if (sel == ACLK_PERI_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_SRC);
		else
			return OSC_HZ;
	case HCLK_PERI_ROOT:
		con = readl(RV1106_PERI_CLKSEL_CON(1));
		sel = FIELD_GET(HCLK_PERI_ROOT_SEL_MASK, con);
		if (sel == HCLK_PERI_ROOT_SEL_200M)
			return RATE_PLL(CLK_200M_SRC);
		else if (sel == HCLK_PERI_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_SRC);
		else if (sel == HCLK_PERI_ROOT_SEL_50M)
			return RATE_PLL(CLK_50M_SRC);
		else
			return OSC_HZ;
	case PCLK_PERI_ROOT:
		con = readl(RV1106_PERI_CLKSEL_CON(1));
		sel = FIELD_GET(PCLK_PERI_ROOT_SEL_MASK, con);
		if (sel == PCLK_PERI_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_SRC);
		else if (sel == PCLK_PERI_ROOT_SEL_50M)
			return RATE_PLL(CLK_50M_SRC);
		else
			return OSC_HZ;
	case ACLK_BUS_ROOT:
		con = readl(RV1106_PERI_CLKSEL_CON(9));
		sel = FIELD_GET(ACLK_BUS_ROOT_SEL_MASK, con);
		if (sel == ACLK_BUS_ROOT_SEL_300M)
			return RATE_PLL(CLK_300M_SRC);
		else if (sel == ACLK_BUS_ROOT_SEL_200M)
			return RATE_PLL(CLK_200M_SRC);
		else if (sel == ACLK_BUS_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_SRC);
		else
			return OSC_HZ;
	case PCLK_TOP_ROOT:
		con = readl(RV1106_CLKSEL_CON(24));
		sel = FIELD_GET(PCLK_TOP_ROOT_SEL_MASK, con);
		if (sel == PCLK_TOP_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_SRC);
		else if (sel == PCLK_TOP_ROOT_SEL_50M)
			return RATE_PLL(CLK_50M_SRC);
		else
			return OSC_HZ;
	case PCLK_PMU_ROOT:
		con = readl(RV1106_PMU_CLKSEL_CON(0));
		sel = FIELD_GET(PCLK_PMU_ROOT_SEL_MASK, con);
		if (sel == PCLK_PMU_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_PMU);
		else
			return OSC_HZ;
	case HCLK_PMU_ROOT:
		con = readl(RV1106_PMU_CLKSEL_CON(0));
		sel = FIELD_GET(HCLK_PMU_ROOT_SEL_MASK, con);
		if (sel == HCLK_PMU_ROOT_SEL_200M)
			return RATE_PLL(CLK_200M_SRC);
		else if (sel == HCLK_PMU_ROOT_SEL_100M)
			return RATE_PLL(CLK_100M_PMU);
		else
			return OSC_HZ;
	default:
		return -ENOENT;
	}
}

static ulong rv1106_peri_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 sel;

	switch (clk_id) {
	case ACLK_PERI_ROOT:
		if (rate >= RATE_PLL(CLK_400M_SRC))
			sel = ACLK_PERI_ROOT_SEL_400M;
		else if (rate >= RATE_PLL(CLK_200M_SRC))
			sel = ACLK_PERI_ROOT_SEL_200M;
		else if (rate >= RATE_PLL(CLK_100M_SRC))
			sel = ACLK_PERI_ROOT_SEL_100M;
		else
			sel = ACLK_PERI_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(ACLK_PERI_ROOT_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(1));
		break;
	case HCLK_PERI_ROOT:
		if (rate >= RATE_PLL(CLK_200M_SRC))
			sel = HCLK_PERI_ROOT_SEL_200M;
		else if (rate >= RATE_PLL(CLK_100M_SRC))
			sel = HCLK_PERI_ROOT_SEL_100M;
		else if (rate >= RATE_PLL(CLK_50M_SRC))
			sel = HCLK_PERI_ROOT_SEL_50M;
		else
			sel = HCLK_PERI_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(HCLK_PERI_ROOT_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(1));
		break;
	case PCLK_PERI_ROOT:
		if (rate >= RATE_PLL(CLK_100M_SRC))
			sel = PCLK_PERI_ROOT_SEL_100M;
		else if (rate >= RATE_PLL(CLK_50M_SRC))
			sel = PCLK_PERI_ROOT_SEL_50M;
		else
			sel = PCLK_PERI_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(PCLK_PERI_ROOT_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(1));
		break;
	case ACLK_BUS_ROOT:
		if (rate >= RATE_PLL(CLK_300M_SRC))
			sel = ACLK_BUS_ROOT_SEL_300M;
		else if (rate >= RATE_PLL(CLK_200M_SRC))
			sel = ACLK_BUS_ROOT_SEL_200M;
		else if (rate >= RATE_PLL(CLK_100M_SRC))
			sel = ACLK_BUS_ROOT_SEL_100M;
		else
			sel = ACLK_BUS_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(ACLK_BUS_ROOT_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(9));
		break;
	case PCLK_TOP_ROOT:
		if (rate >= RATE_PLL(CLK_100M_SRC))
			sel = PCLK_TOP_ROOT_SEL_100M;
		else if (rate >= RATE_PLL(CLK_50M_SRC))
			sel = PCLK_TOP_ROOT_SEL_50M;
		else
			sel = PCLK_TOP_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(PCLK_TOP_ROOT_SEL_MASK, sel),
		       RV1106_CLKSEL_CON(24));
		break;
	case PCLK_PMU_ROOT:
		if (rate >= RATE_PLL(CLK_100M_PMU))
			sel = PCLK_PMU_ROOT_SEL_100M;
		else
			sel = PCLK_PMU_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(PCLK_PMU_ROOT_SEL_MASK, sel),
		       RV1106_PMU_CLKSEL_CON(0));
		break;
	case HCLK_PMU_ROOT:
		if (rate >= RATE_PLL(CLK_200M_SRC))
			sel = HCLK_PMU_ROOT_SEL_200M;
		else if (rate >= RATE_PLL(CLK_100M_PMU))
			sel = HCLK_PMU_ROOT_SEL_100M;
		else
			sel = HCLK_PMU_ROOT_SEL_24M;
		writel(FIELD_PREP_WM16(HCLK_PMU_ROOT_SEL_MASK, sel),
		       RV1106_PMU_CLKSEL_CON(0));
		break;
	default:
		return -EINVAL;
	}

	return rv1106_peri_get_rate(priv, clk_id);
}

static ulong rv1106_mmc_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case CCLK_SRC_EMMC:
		con = readl(RV1106_PERI_CLKSEL_CON(7));
		sel = FIELD_GET(CCLK_SRC_EMMC_SEL_MASK, con);
		div = FIELD_GET(CCLK_SRC_EMMC_DIV_MASK, con);
		break;
	case CCLK_SRC_SDIO:
		con = readl(RV1106_VO_CLKSEL_CON(2));
		sel = FIELD_GET(CCLK_SRC_SDIO_SEL_MASK, con);
		div = FIELD_GET(CCLK_SRC_SDIO_DIV_MASK, con);
		break;
	case CCLK_SRC_SDMMC:
		con = readl(RV1106_VI_CLKSEL_CON(1));
		sel = FIELD_GET(CCLK_SRC_SDMMC_SEL_MASK, con);
		div = FIELD_GET(CCLK_SRC_SDMMC_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_MMC_SEL_400M)
		return DIV_TO_RATE_PLL(CLK_400M_SRC, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1106_mmc_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, CCLK_SRC_EMMC_DIV_MASK, 1))
		sel = CLK_MMC_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, CLK_400M_SRC, rate, CCLK_SRC_EMMC_DIV_MASK, 0))
		sel = CLK_MMC_SEL_400M;
	else
		return -EINVAL;

	switch (clk_id) {
	case CCLK_SRC_EMMC:
		writel(FIELD_PREP_WM16(CCLK_SRC_EMMC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SRC_EMMC_DIV_MASK, div - 1),
		       RV1106_PERI_CLKSEL_CON(7));
		break;
	case CCLK_SRC_SDIO:
		writel(FIELD_PREP_WM16(CCLK_SRC_SDIO_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SRC_SDIO_DIV_MASK, div - 1),
		       RV1106_VO_CLKSEL_CON(2));
		break;
	case CCLK_SRC_SDMMC:
		writel(FIELD_PREP_WM16(CCLK_SRC_SDMMC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(CCLK_SRC_SDMMC_DIV_MASK, div - 1),
		       RV1106_VI_CLKSEL_CON(1));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_mmc_get_rate(priv, clk_id);
}

static ulong rv1106_sfc_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, div, sel;

	switch (clk_id) {
	case SCLK_SFC:
		con = readl(RV1106_PERI_CLKSEL_CON(7));
		sel = FIELD_GET(SCLK_SFC_SEL_MASK, con);
		div = FIELD_GET(SCLK_SFC_DIV_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == SCLK_SFC_SEL_500M)
		return DIV_TO_RATE_PLL(CLK_500M_SRC, div);
	else if (sel == SCLK_SFC_SEL_300M)
		return DIV_TO_RATE_PLL(CLK_300M_SRC, div);
	else if (sel == SCLK_SFC_SEL_200M)
		return DIV_TO_RATE_PLL(CLK_200M_SRC, div);
	else
		return DIV_TO_RATE_OSC(div);
}

static ulong rv1106_sfc_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div, sel;

	if (RATE_TO_DIV_OSC(div, rate, SCLK_SFC_DIV_MASK, 1))
		sel = SCLK_SFC_SEL_24M;
	else if (RATE_TO_DIV_PLL(div, CLK_500M_SRC, rate, SCLK_SFC_DIV_MASK, 1))
		sel = SCLK_SFC_SEL_500M;
	else if (RATE_TO_DIV_PLL(div, CLK_300M_SRC, rate, SCLK_SFC_DIV_MASK, 1))
		sel = SCLK_SFC_SEL_300M;
	else if (RATE_TO_DIV_PLL(div, CLK_200M_SRC, rate, SCLK_SFC_DIV_MASK, 0))
		sel = SCLK_SFC_SEL_200M;
	else
		return -EINVAL;

	switch (clk_id) {
	case SCLK_SFC:
		writel(FIELD_PREP_WM16(SCLK_SFC_SEL_MASK, sel) |
		       FIELD_PREP_WM16(SCLK_SFC_DIV_MASK, div - 1),
		       RV1106_PERI_CLKSEL_CON(7));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_sfc_get_rate(priv, clk_id);
}

static ulong rv1106_i2c_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_I2C1:
		con = readl(RV1106_PMU_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_I2C1_SEL_MASK, con);
		if (sel == CLK_I2C1_SEL_200M)
			return RATE_PLL(CLK_200M_SRC);
		else if (sel == CLK_I2C1_SEL_100M)
			return RATE_PLL(CLK_100M_SRC);
		else if (sel == CLK_I2C1_SEL_24M)
			return OSC_HZ;
		else
			return 32768;
	case CLK_I2C0:
		con = readl(RV1106_PERI_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_I2C0_SEL_MASK, con);
		break;
	case CLK_I2C2:
		con = readl(RV1106_PERI_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_I2C2_SEL_MASK, con);
		break;
	case CLK_I2C3:
		con = readl(RV1106_PERI_CLKSEL_CON(1));
		sel = FIELD_GET(CLK_I2C3_SEL_MASK, con);
		break;
	case CLK_I2C4:
		con = readl(RV1106_PERI_CLKSEL_CON(2));
		sel = FIELD_GET(CLK_I2C4_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_I2C_SEL_200M)
		return RATE_PLL(CLK_200M_SRC);
	else if (sel == CLK_I2C_SEL_100M)
		return RATE_PLL(CLK_100M_SRC);
	else if (sel == CLK_I2C_SEL_50M)
		return RATE_PLL(CLK_50M_SRC);
	else
		return OSC_HZ;
}

static ulong rv1106_i2c_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_200M_SRC))
		sel = CLK_I2C_SEL_200M;
	else if (rate >= RATE_PLL(CLK_100M_SRC))
		sel = CLK_I2C_SEL_100M;
	else if (rate >= RATE_PLL(CLK_50M_SRC))
		sel = CLK_I2C_SEL_50M;
	else
		sel = CLK_I2C_SEL_24M;

	switch (clk_id) {
	case CLK_I2C1:
		if (rate >= RATE_PLL(CLK_200M_SRC))
			sel = CLK_I2C1_SEL_200M;
		else if (rate >= RATE_PLL(CLK_100M_SRC))
			sel = CLK_I2C1_SEL_100M;
		else if (rate >= OSC_HZ)
			sel = CLK_I2C1_SEL_24M;
		else
			sel = CLK_I2C1_SEL_32K;
		writel(FIELD_PREP_WM16(CLK_I2C1_SEL_MASK, sel),
		       RV1106_CLKSEL_CON(71));
		break;
	case CLK_I2C0:
		writel(FIELD_PREP_WM16(CLK_I2C0_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(1));
		break;
	case CLK_I2C2:
		writel(FIELD_PREP_WM16(CLK_I2C2_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(1));
		break;
	case CLK_I2C3:
		writel(FIELD_PREP_WM16(CLK_I2C3_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(1));
		break;
	case CLK_I2C4:
		writel(FIELD_PREP_WM16(CLK_I2C4_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(2));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_i2c_get_rate(priv, clk_id);
}

static ulong rv1106_spi_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_SPI0:
		con = readl(RV1106_VEPU_CLKSEL_CON(0));
		sel = FIELD_GET(CLK_SPI0_SEL_MASK, con);
		break;
	case CLK_SPI1:
		con = readl(RV1106_PERI_CLKSEL_CON(6));
		sel = FIELD_GET(CLK_SPI1_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_SPI_SEL_200M)
		return RATE_PLL(CLK_200M_SRC);
	else if (sel == CLK_SPI_SEL_100M)
		return RATE_PLL(CLK_100M_SRC);
	else if (sel == CLK_SPI_SEL_50M)
		return RATE_PLL(CLK_50M_SRC);
	else
		return OSC_HZ;
}

static ulong rv1106_spi_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_200M_SRC))
		sel = CLK_SPI_SEL_200M;
	else if (rate >= RATE_PLL(CLK_100M_SRC))
		sel = CLK_SPI_SEL_100M;
	else if (rate >= RATE_PLL(CLK_50M_SRC))
		sel = CLK_SPI_SEL_50M;
	else
		sel = CLK_SPI_SEL_24M;

	switch (clk_id) {
	case CLK_SPI0:
		writel(FIELD_PREP_WM16(CLK_SPI0_SEL_MASK, sel),
		       RV1106_VEPU_CLKSEL_CON(0));
		break;
	case CLK_SPI1:
		writel(FIELD_PREP_WM16(CLK_SPI1_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(6));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_spi_get_rate(priv, clk_id);
}

static ulong rv1106_pwm_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, sel;

	switch (clk_id) {
	case CLK_PWM0_PERI:
		con = readl(RV1106_PERI_CLKSEL_CON(11));
		sel = FIELD_GET(CLK_PWM0_SEL_MASK, con);
		break;
	case CLK_PWM1_PERI:
		con = readl(RV1106_PERI_CLKSEL_CON(6));
		sel = FIELD_GET(CLK_PWM1_SEL_MASK, con);
		break;
	case CLK_PWM2_PERI:
		con = readl(RV1106_PERI_CLKSEL_CON(6));
		sel = FIELD_GET(CLK_PWM2_SEL_MASK, con);
		break;
	default:
		return -ENOENT;
	}

	if (sel == CLK_PWM_SEL_100M)
		return RATE_PLL(CLK_100M_SRC);
	else if (sel == CLK_PWM_SEL_50M)
		return RATE_PLL(CLK_50M_SRC);
	else
		return OSC_HZ;
}

static ulong rv1106_pwm_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 sel;

	if (rate >= RATE_PLL(CLK_100M_SRC))
		sel = CLK_PWM_SEL_100M;
	else if (rate >= RATE_PLL(CLK_50M_SRC))
		sel = CLK_PWM_SEL_50M;
	else
		sel = CLK_PWM_SEL_24M;

	switch (clk_id) {
	case CLK_PWM0_PERI:
		writel(FIELD_PREP_WM16(CLK_PWM0_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(11));
		break;
	case CLK_PWM1_PERI:
		writel(FIELD_PREP_WM16(CLK_PWM1_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(6));
		break;
	case CLK_PWM2_PERI:
		writel(FIELD_PREP_WM16(CLK_PWM2_SEL_MASK, sel),
		       RV1106_PERI_CLKSEL_CON(6));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_pwm_get_rate(priv, clk_id);
}

static ulong rv1106_adc_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, div;

	switch (clk_id) {
	case CLK_SARADC:
		con = readl(RV1106_PERI_CLKSEL_CON(6));
		div = FIELD_GET(CLK_SARADC_DIV_MASK, con);
		return DIV_TO_RATE_OSC(div);
	case CLK_TSADC_TSEN:
		con = readl(RV1106_VO_CLKSEL_CON(3));
		div = FIELD_GET(CLK_TSADC_TSEN_DIV_MASK, con);
		return DIV_TO_RATE_OSC(div);
	case CLK_TSADC:
		con = readl(RV1106_VO_CLKSEL_CON(3));
		div = FIELD_GET(CLK_TSADC_DIV_MASK, con);
		return DIV_TO_RATE_OSC(div);
	default:
		return -ENOENT;
	}
}

static ulong rv1106_adc_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div;

	switch (clk_id) {
	case CLK_SARADC:
		if (!RATE_TO_DIV_OSC(div, rate, CLK_SARADC_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_SARADC_DIV_MASK, div - 1),
		       RV1106_PERI_CLKSEL_CON(6));
		break;
	case CLK_TSADC_TSEN:
		if (!RATE_TO_DIV_OSC(div, rate, CLK_TSADC_TSEN_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_TSADC_TSEN_DIV_MASK, div - 1),
		       RV1106_VO_CLKSEL_CON(3));
		break;
	case CLK_TSADC:
		if (!RATE_TO_DIV_OSC(div, rate, CLK_TSADC_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_TSADC_DIV_MASK, div - 1),
		       RV1106_VO_CLKSEL_CON(3));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_adc_get_rate(priv, clk_id);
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

static ulong rv1106_uart_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, reg, sel, src_div, src_sel;
	ulong m, n;

	switch (clk_id) {
	case SCLK_UART0:
		reg = 5;
		break;
	case SCLK_UART1:
		reg = 7;
		break;
	case SCLK_UART2:
		reg = 9;
		break;
	case SCLK_UART3:
		reg = 11;
		break;
	case SCLK_UART4:
		reg = 13;
		break;
	case SCLK_UART5:
		reg = 15;
		break;
	default:
		return -ENOENT;
	}

	con = readl(RV1106_CLKSEL_CON(reg));
	if (reg == 5) {
		src_sel = FIELD_GET(CLK_UART0_SRC_SEL_MASK, con);
		src_div = FIELD_GET(CLK_UART0_SRC_DIV_MASK, con);
	} else {
		src_sel = FIELD_GET(CLK_UART_SRC_SEL_MASK, con);
		src_div = FIELD_GET(CLK_UART_SRC_DIV_MASK, con);
	}

	con = readl(RV1106_CLKSEL_CON(reg + 2));
	sel = FIELD_GET(CLK_UART_SEL_MASK, con);

	if (sel == CLK_UART_SEL_SRC) {
		if (src_sel == CLK_UART_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, src_div);
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, src_div);
	} else if (sel == CLK_UART_SEL_FRAC) {
		con = readl(RV1106_CLKSEL_CON(reg + 1));
		m = FIELD_GET(CLK_UART_FRAC_NUMERATOR_MASK, con);
		n = FIELD_GET(CLK_UART_FRAC_DENOMINATOR_MASK, con);
		if (src_sel == CLK_UART_SRC_SEL_CPLL)
			return DIV_TO_RATE_PLL(PLL_CPLL, src_div) * m / n;
		else
			return DIV_TO_RATE_PLL(PLL_GPLL, src_div) * m / n;
	} else {
		return OSC_HZ;
	}
}

static ulong rv1106_uart_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				  ulong rate)
{
	u32 con, reg, sel, src_div, src_sel;
	ulong m = 0, n = 0;

	switch (clk_id) {
	case SCLK_UART0:
		reg = 5;
		break;
	case SCLK_UART1:
		reg = 7;
		break;
	case SCLK_UART2:
		reg = 9;
		break;
	case SCLK_UART3:
		reg = 11;
		break;
	case SCLK_UART4:
		reg = 13;
		break;
	case SCLK_UART5:
		reg = 15;
		break;
	default:
		return -ENOENT;
	}

	if (rate == OSC_HZ) {
		src_sel = CLK_UART_SRC_SEL_GPLL;
		src_div = 2;
		sel = CLK_UART_SEL_24M;
	} else if (RATE_TO_DIV_PLL(src_div, PLL_GPLL, rate, CLK_UART0_SRC_DIV_MASK, 1)) {
		src_sel = CLK_UART_SRC_SEL_GPLL;
		sel = CLK_UART_SEL_SRC;
	} else if (RATE_TO_DIV_PLL(src_div, PLL_CPLL, rate, CLK_UART0_SRC_DIV_MASK, 1)) {
		src_sel = CLK_UART_SRC_SEL_CPLL;
		sel = CLK_UART_SEL_SRC;
	} else {
		src_sel = CLK_UART_SRC_SEL_GPLL;
		src_div = 2;
		sel = CLK_UART_SEL_FRAC;
		rational_best_approximation(rate, RATE_PLL(PLL_GPLL) / src_div,
					    GENMASK(16 - 1, 0),
					    GENMASK(16 - 1, 0),
					    &m, &n);
	}

	if (reg == 5)
		con = FIELD_PREP_WM16(CLK_UART0_SRC_SEL_MASK, src_sel) |
		      FIELD_PREP_WM16(CLK_UART0_SRC_DIV_MASK, src_div - 1);
	else
		con = FIELD_PREP_WM16(CLK_UART_SRC_SEL_MASK, src_sel) |
		      FIELD_PREP_WM16(CLK_UART_SRC_DIV_MASK, src_div - 1);
	writel(con, RV1106_CLKSEL_CON(reg));

	writel(FIELD_PREP_WM16(CLK_UART_SEL_MASK, sel),
	       RV1106_CLKSEL_CON(reg + 2));

	if (m && n)
		writel(FIELD_PREP(CLK_UART_FRAC_NUMERATOR_MASK, m) |
		       FIELD_PREP(CLK_UART_FRAC_DENOMINATOR_MASK, n),
		       RV1106_CLKSEL_CON(reg + 1));

	return rv1106_uart_get_rate(priv, clk_id);
}

static ulong rv1106_eth_get_rate(struct rv1106_clk_priv *priv, ulong clk_id)
{
	u32 con, div;

	switch (clk_id) {
	case CLK_GMAC0_REF_50M:
		return RATE_PLL(CLK_50M_SRC);
	case CLK_GMAC0_TX_50M_O:
		con = readl(RV1106_VO_CLKSEL_CON(2));
		div = FIELD_GET(CLK_GMAC0_TX_50M_O_DIV_MASK, con);
		return DIV_TO_RATE_PLL(CLK_50M_SRC, div);
	default:
		return -ENOENT;
	}
}

static ulong rv1106_eth_set_rate(struct rv1106_clk_priv *priv, ulong clk_id,
				 ulong rate)
{
	u32 div;

	switch (clk_id) {
	case CLK_GMAC0_REF_50M:
		break;
	case CLK_GMAC0_TX_50M_O:
		if (!RATE_TO_DIV_PLL(div, CLK_50M_SRC, rate, CLK_GMAC0_TX_50M_O_DIV_MASK, 0))
			return -EINVAL;
		writel(FIELD_PREP_WM16(CLK_GMAC0_TX_50M_O_DIV_MASK, div - 1),
		       RV1106_VO_CLKSEL_CON(2));
		break;
	default:
		return -ENOENT;
	}

	return rv1106_eth_get_rate(priv, clk_id);
}

static ulong rv1106_clk_get_rate(struct clk *clk)
{
	struct rv1106_clk_priv *priv = dev_get_priv(clk->dev);
	ulong rate = 0;

	switch (clk->id) {
	case ARMCLK:
	case PLL_APLL:
	case PLL_CPLL:
	case PLL_DPLL:
	case PLL_GPLL:
	case CLK_50M_SRC:
	case CLK_100M_SRC:
	case CLK_150M_SRC:
	case CLK_200M_SRC:
	case CLK_250M_SRC:
	case CLK_300M_SRC:
	case CLK_400M_SRC:
	case CLK_500M_SRC:
	case CLK_100M_PMU:
		rate = rv1106_pll_get_rate(priv, clk->id);
		break;
	case ACLK_PERI_ROOT:
	case HCLK_PERI_ROOT:
	case PCLK_PERI_ROOT:
	case ACLK_BUS_ROOT:
	case PCLK_TOP_ROOT:
	case PCLK_PMU_ROOT:
	case HCLK_PMU_ROOT:
		rate = rv1106_peri_get_rate(priv, clk->id);
		break;
	case CCLK_SRC_EMMC:
	case CCLK_SRC_SDIO:
	case CCLK_SRC_SDMMC:
		rate = rv1106_mmc_get_rate(priv, clk->id);
		break;
	case SCLK_EMMC_SAMPLE:
		rate = rv1106_mmc_get_rate(priv, CCLK_SRC_EMMC) / 2;
		break;
	case SCLK_SDIO_SAMPLE:
		rate = rv1106_mmc_get_rate(priv, CCLK_SRC_SDIO) / 2;
		break;
	case SCLK_SDMMC_SAMPLE:
		rate = rv1106_mmc_get_rate(priv, CCLK_SRC_SDMMC) / 2;
		break;
	case SCLK_SFC:
		rate = rv1106_sfc_get_rate(priv, clk->id);
		break;
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
		rate = rv1106_i2c_get_rate(priv, clk->id);
		break;
	case CLK_SPI0:
	case CLK_SPI1:
		rate = rv1106_spi_get_rate(priv, clk->id);
		break;
	case CLK_PWM0_PERI:
	case CLK_PWM1_PERI:
	case CLK_PWM2_PERI:
		rate = rv1106_pwm_get_rate(priv, clk->id);
		break;
	case CLK_SARADC:
	case CLK_TSADC_TSEN:
	case CLK_TSADC:
		rate = rv1106_adc_get_rate(priv, clk->id);
		break;
	case SCLK_UART0:
	case SCLK_UART1:
	case SCLK_UART2:
	case SCLK_UART3:
	case SCLK_UART4:
	case SCLK_UART5:
		rate = rv1106_uart_get_rate(priv, clk->id);
		break;
	case CLK_GMAC0_REF_50M:
	case CLK_GMAC0_TX_50M_O:
		rate = rv1106_eth_get_rate(priv, clk->id);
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

static ulong rv1106_clk_set_rate(struct clk *clk, ulong rate)
{
	struct rv1106_clk_priv *priv = dev_get_priv(clk->dev);
	ulong ret = 0;

	switch (clk->id) {
	case ARMCLK:
	case PLL_APLL:
	case PLL_CPLL:
	case PLL_GPLL:
	case CLK_50M_SRC:
	case CLK_100M_SRC:
	case CLK_150M_SRC:
	case CLK_200M_SRC:
	case CLK_250M_SRC:
	case CLK_300M_SRC:
	case CLK_400M_SRC:
	case CLK_500M_SRC:
	case CLK_100M_PMU:
		ret = rv1106_pll_set_rate(priv, clk->id, rate);
		break;
	case ACLK_PERI_ROOT:
	case HCLK_PERI_ROOT:
	case PCLK_PERI_ROOT:
	case ACLK_BUS_ROOT:
	case PCLK_TOP_ROOT:
	case PCLK_PMU_ROOT:
	case HCLK_PMU_ROOT:
		ret = rv1106_peri_set_rate(priv, clk->id, rate);
		break;
	case CCLK_SRC_EMMC:
	case CCLK_SRC_SDIO:
	case CCLK_SRC_SDMMC:
		ret = rv1106_mmc_set_rate(priv, clk->id, rate);
		break;
	case SCLK_SFC:
		ret = rv1106_sfc_set_rate(priv, clk->id, rate);
		break;
	case CLK_I2C0:
	case CLK_I2C1:
	case CLK_I2C2:
	case CLK_I2C3:
	case CLK_I2C4:
		ret = rv1106_i2c_set_rate(priv, clk->id, rate);
		break;
	case CLK_SPI0:
	case CLK_SPI1:
		ret = rv1106_spi_set_rate(priv, clk->id, rate);
		break;
	case CLK_PWM0_PERI:
	case CLK_PWM1_PERI:
	case CLK_PWM2_PERI:
		ret = rv1106_pwm_set_rate(priv, clk->id, rate);
		break;
	case CLK_SARADC:
	case CLK_TSADC_TSEN:
	case CLK_TSADC:
		ret = rv1106_adc_set_rate(priv, clk->id, rate);
		break;
	case SCLK_UART0:
	case SCLK_UART1:
	case SCLK_UART2:
	case SCLK_UART3:
	case SCLK_UART4:
	case SCLK_UART5:
		ret = rv1106_uart_set_rate(priv, clk->id, rate);
		break;
	case CLK_GMAC0_REF_50M:
	case CLK_GMAC0_TX_50M_O:
		ret = rv1106_eth_set_rate(priv, clk->id, rate);
		break;
	case CLK_REF_USBOTG:
	case TCLK_WDT_NS:
		ret = OSC_HZ;
		break;
	/* Might occur in cru assigned-clocks, can be ignored here */
	case CLK_339M_SRC:
	case CLK_450M_SRC:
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

static const struct clk_ops rv1106_clk_ops = {
	.get_rate = rv1106_clk_get_rate,
	.set_rate = rv1106_clk_set_rate,
};

static int rv1106_clk_probe(struct udevice *dev)
{
	struct rv1106_clk_priv *priv = dev_get_priv(dev);

	/* Change APLL from using reset default 546 MHz to 816 MHz */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		rv1106_pll_set_rate(priv, PLL_APLL, APLL_HZ);

	/* Change CPLL from using reset default 996 MHz to 1000 MHz */
	if (priv->cpll_hz != CPLL_HZ)
		rv1106_pll_set_rate(priv, PLL_CPLL, CPLL_HZ);

	/* Ensure GPLL is running at 1188 MHz */
	if (priv->gpll_hz != GPLL_HZ)
		rv1106_pll_set_rate(priv, PLL_GPLL, GPLL_HZ);

	/* Change clk_core_gpll_src_div from default 1 to 0 */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		writel(FIELD_PREP_WM16(CLK_CORE_DIV_MASK, 0),
		       RV1106_CORE_CLKSEL_CON(0));

	return 0;
}

static int rv1106_clk_bind(struct udevice *dev)
{
	int ret;

	/* Ensure clocks are initialized after bind in SPL build */
	if (IS_ENABLED(CONFIG_SPL_BUILD))
		dev_or_flags(dev, DM_FLAG_PROBE_AFTER_BIND);

	/* The sysreset driver does not have a device node, so bind it here */
	ret = rockchip_sysreset_bind(dev, RV1106_CRU_BASE, RV1106_GLB_RST_ST,
				     RV1106_GLB_SRST_FST, RV1106_GLB_SRST_SND);
	if (ret)
		log_debug("Warning: sysreset bind failed: ret=%d\n", ret);

	if (!CONFIG_IS_ENABLED(RESET_ROCKCHIP))
		return 0;

	ret = rv1106_reset_bind_lut(dev, RV1106_PMU_SOFTRST_CON00, 31745);
	if (ret)
		log_debug("Warning: software reset bind failed: ret=%d\n", ret);

	return 0;
}

static const struct udevice_id rv1106_clk_ids[] = {
	{ .compatible = "rockchip,rv1106-cru" },
	{ }
};

U_BOOT_DRIVER(rockchip_rv1106_cru) = {
	.name		= "rockchip_rv1106_cru",
	.id		= UCLASS_CLK,
	.of_match	= rv1106_clk_ids,
	.priv_auto	= sizeof(struct rv1106_clk_priv),
	.ops		= &rv1106_clk_ops,
	.bind		= rv1106_clk_bind,
	.probe		= rv1106_clk_probe,
};
