/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright Contributors to the U-Boot project. */

#ifndef _ASM_ARCH_CRU_RV1126B_H
#define _ASM_ARCH_CRU_RV1126B_H

#include <linux/bitfield.h>
#include <linux/bitops.h>

#define MHz				1000000
#define KHz				1000
#define OSC_HZ				(24 * MHz)

#define RV1126B_CRU_BASE		0x20000000

/* Offsets from the start of the CRU, as used by the PLL and reset helpers */
#define RV1126B_PLL_CON(x)		((x) * 0x4)
#define RV1126B_PERIPLL_CON(x)		(0x20000 + (x) * 0x4)
#define RV1126B_MODE_CON		0x280
#define RV1126B_SOFTRST_CON0		0xa00
#define RV1126B_GLB_SRST_FST		0xc08
#define RV1126B_GLB_SRST_SND		0xc0c

/* The soft resets go up to the last register of the VCP CRU, at 0xb0000 */
#define RV1126B_SOFTRST_NUM		(0xb0000 / 4 + 0x40)

/* Addresses */
#define RV1126B_CLKSEL_CON(x)		(RV1126B_CRU_BASE + 0x300 + (x) * 0x4)
#define RV1126B_CLKGATE_CON(x)		(RV1126B_CRU_BASE + 0x800 + (x) * 0x4)
#define RV1126B_PERISOFTRST_CON(x)	(RV1126B_CRU_BASE + 0x20a00 + (x) * 0x4)

enum rv1126b_pll_id {
	GPLL,
	AUPLL,
	CPLL,
	PLL_COUNT,
};

struct rv1126b_clk_priv {
	void *cru;
	ulong gpll_hz;
	ulong aupll_hz;
	ulong cpll_hz;
};

struct pll_rate_table {
	unsigned long rate;
	unsigned int fbdiv;
	unsigned int postdiv1;
	unsigned int refdiv;
	unsigned int postdiv2;
	unsigned int dsmpd;
	unsigned int frac;
};

/* CLKSEL_CON01 */
#define CLK_CPLL_DIV10_SEL_MASK		BIT(15)
#define CLK_CPLL_DIV10_DIV_MASK		GENMASK(9, 5)

/* CLKSEL_CON02 */
#define CLK_GPLL_DIV6_DIV_MASK		GENMASK(9, 5)

/* CLKSEL_CON45 to 47, same layout for SDMMC0, SDMMC1 and eMMC */
#define CCLK_MMC_SEL_MASK		GENMASK(9, 8)
#define CCLK_MMC_DIV_MASK		GENMASK(7, 0)

/* CLKSEL_CON45 */
#define CLK_GMAC_PTP_REF_DIV_MASK	GENMASK(15, 11)
#define CLK_GMAC_PTP_REF_SEL_MASK	BIT(10)

/* CLKSEL_CON46 */
#define TCLK_WDT_NS_SEL_MASK		BIT(12)

/* CLKSEL_CON60 */
#define CLK_CORE_PLL_DIV_MASK		GENMASK(2, 0)

/* CLKSEL_CON63 */
#define CLK_SARADC0_SEL_MASK		BIT(12)
#define CLK_SARADC0_DIV_MASK		GENMASK(2, 0)

/* CLKSEL_CON69 */
#define CLK_MAC_OUT2IO_DIV_MASK		GENMASK(14, 8)
#define CLK_MAC_OUT2IO_SEL_MASK		GENMASK(7, 6)

/* CLKGATE_CON15 */
#define CLK_MAC_OUT2IO_GATE		BIT(8)

/* Parents of the MMC and MAC_OUT2IO clocks */
#define CLK_SEL_GPLL			0
#define CLK_SEL_CPLL			1
#define CLK_SEL_24M			2

#endif /* _ASM_ARCH_CRU_RV1126B_H */
