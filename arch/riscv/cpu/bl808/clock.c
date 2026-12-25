// SPDX-License-Identifier: GPL-2.0+
/*
 * Early clock setup of Bouffalo Lab BL808
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <asm/arch/hardware.h>
#include <asm/csr.h>
#include <asm/io.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/delay.h>

/*
 * All the PLLs have the same registers. The output frequency of the VCO is
 * XTAL / REFDIV * SDMIN / 2^11, but for WIFIPLL which has more fractional bits.
 */
#define PLL_CFG0			0x00
#define  PLL_CFG0_PU			BIT(10)
#define  PLL_CFG0_PU_SFREG		BIT(9)
#define  PLL_CFG0_FBDV_RSTB		BIT(2)
#define  PLL_CFG0_SDM_RSTB		BIT(0)
#define PLL_CFG1			0x04
#define  PLL_CFG1_REFCLK_SEL		GENMASK(17, 16)
#define  PLL_CFG1_REFDIV		GENMASK(11, 8)
#define  PLL_CFG1_EVEN_DIV_EN		BIT(7)
#define  PLL_CFG1_EVEN_DIV_RATIO	GENMASK(6, 0)
#define PLL_CFG2			0x08
#define  PLL_CFG2_INT_FRAC_SW		BIT(8)
#define  PLL_CFG2_ICP_1U		GENMASK(7, 6)
#define  PLL_CFG2_ICP_5U		GENMASK(5, 4)
#define PLL_CFG3			0x0c
#define  PLL_CFG3_RZ			GENMASK(18, 16)
#define  PLL_CFG3_CZ			GENMASK(15, 14)
#define  PLL_CFG3_C3			GENMASK(13, 12)
#define  PLL_CFG3_R4_SHORT		BIT(8)
#define  PLL_CFG3_C4_EN			BIT(0)
#define PLL_CFG4			0x10
#define  PLL_CFG4_SEL_SAMPLE_CLK	GENMASK(1, 0)
#define PLL_CFG5			0x14
#define  WIFIPLL_CFG5_VCO_DIV3_EN	BIT(12)
#define  PLL_CFG5_VCO_SPEED		GENMASK(2, 0)
#define PLL_CFG6			0x18
#define  WIFIPLL_CFG6_SDM_CTRL_HW	BIT(31)
#define  WIFIPLL_CFG6_SDM_BYPASS	BIT(28)
#define  WIFIPLL_CFG6_SDMIN		GENMASK(25, 0)
#define  PLL_CFG6_SDM_BYPASS		BIT(24)
#define  PLL_CFG6_SDMIN			GENMASK(18, 0)
#define PLL_CFG8			0x20
#define  WIFIPLL_CFG8_EN_CTRL_HW	BIT(31)
#define  WIFIPLL_CFG8_EN_DIV10		BIT(5)
#define  WIFIPLL_CFG8_EN_DIV8		BIT(4)
#define  WIFIPLL_CFG8_EN_DIV6		BIT(3)
#define  WIFIPLL_CFG8_EN_DIV5		BIT(2)
#define  WIFIPLL_CFG8_EN_DIV4		BIT(1)
#define  CPUPLL_CFG8_EN_DIV5		BIT(5)
#define  CPUPLL_CFG8_EN_DIV4		BIT(4)
#define  CPUPLL_CFG8_EN_DIV2P5		BIT(2)
#define  CPUPLL_CFG8_EN_DIV2		BIT(1)
#define  CPUPLL_CFG8_EN_DIV1		BIT(0)
#define PLL_CFG9			0x24
#define  UHSPLL_CFG9_SSC_EN		BIT(0)

#define UHSPLL_BASE			((void __iomem *)BL808_GLB_BASE + 0x7d0)
#define WIFIPLL_BASE			((void __iomem *)BL808_GLB_BASE + 0x810)
#define CPUPLL_BASE			((void __iomem *)BL808_CCI_BASE + 0x7d0)

/* In the always-on domain */
#define HBN_GLB				0x30
#define  HBN_GLB_UART_CLK_SEL_XCLK	BIT(15)
#define  HBN_GLB_XCLK_SEL_XTAL		BIT(0)

/* MM_GLB_CLK_CTRL_CPU */
#define CLK_CTRL_CPU_BCLK2X_PROT_DONE	BIT(20)
#define CLK_CTRL_CPU_BCLK2X_ACT_PULSE	BIT(18)
#define CLK_CTRL_CPU_ROOT_SEL_PLL	BIT(11)
#define CLK_CTRL_CPU_XCLK_SEL_XTAL	BIT(10)
#define CLK_CTRL_CPU_CPU_CLK_SEL	GENMASK(9, 8)
#define  CPU_CLK_SEL_CPUPLL		2
#define CLK_CTRL_CPU_UART_CLK_SEL	GENMASK(5, 4)
#define  UART_CLK_SEL_XCLK		2

/* MM_GLB_CLK_CPU */
#define CLK_CPU_BCLK2X_DIV		GENMASK(23, 16)
#define CLK_CPU_CPU_DIV			GENMASK(7, 0)

/* MM_MISC_CPU_RTC */
#define CPU_RTC_EN			BIT(31)
#define CPU_RTC_DIV			GENMASK(9, 0)

#define XTAL_MHZ			40
#define CPUPLL_MHZ			400
#define TIMEBASE_MHZ			1

struct bl808_pll_cfg {
	void __iomem *base;
	u32 refclk_sel;
	u32 cfg1;
	u32 cfg2;
	u32 cfg3;
	u32 cfg4;
	u32 cfg5;
	u32 cfg6;
	u32 cfg8;
};

/* 960 MHz */
static const struct bl808_pll_cfg wifipll_cfg = {
	.base = WIFIPLL_BASE,
	.refclk_sel = 1,
	.cfg1 = FIELD_PREP_CONST(PLL_CFG1_REFDIV, 2),
	.cfg2 = FIELD_PREP_CONST(PLL_CFG2_ICP_5U, 2),
	.cfg3 = FIELD_PREP_CONST(PLL_CFG3_RZ, 3) | FIELD_PREP_CONST(PLL_CFG3_CZ, 1) |
		FIELD_PREP_CONST(PLL_CFG3_C3, 2) | PLL_CFG3_R4_SHORT,
	.cfg4 = 1,
	.cfg5 = 5,
	.cfg6 = WIFIPLL_CFG6_SDM_CTRL_HW | WIFIPLL_CFG6_SDM_BYPASS |
		FIELD_PREP_CONST(WIFIPLL_CFG6_SDMIN, 0x1800000),
	.cfg8 = WIFIPLL_CFG8_EN_CTRL_HW | WIFIPLL_CFG8_EN_DIV10 |
		WIFIPLL_CFG8_EN_DIV8 | WIFIPLL_CFG8_EN_DIV6 |
		WIFIPLL_CFG8_EN_DIV5 | WIFIPLL_CFG8_EN_DIV4,
};

/* 400 MHz */
static const struct bl808_pll_cfg cpupll_cfg = {
	.base = CPUPLL_BASE,
	.cfg1 = FIELD_PREP_CONST(PLL_CFG1_REFDIV, 4),
	.cfg2 = PLL_CFG2_INT_FRAC_SW | FIELD_PREP_CONST(PLL_CFG2_ICP_1U, 1),
	.cfg3 = FIELD_PREP_CONST(PLL_CFG3_RZ, 5) | FIELD_PREP_CONST(PLL_CFG3_CZ, 2) |
		FIELD_PREP_CONST(PLL_CFG3_C3, 2) | PLL_CFG3_C4_EN,
	.cfg4 = 1,
	.cfg5 = 3,
	.cfg6 = FIELD_PREP_CONST(PLL_CFG6_SDMIN, 0x14000),
	.cfg8 = CPUPLL_CFG8_EN_DIV5 | CPUPLL_CFG8_EN_DIV4 |
		CPUPLL_CFG8_EN_DIV2P5 | CPUPLL_CFG8_EN_DIV2 |
		CPUPLL_CFG8_EN_DIV1,
};

static void pll_power_off(void __iomem *base)
{
	clrbits_le32(base + PLL_CFG0, PLL_CFG0_PU);
	clrbits_le32(base + PLL_CFG0, PLL_CFG0_PU_SFREG);
}

static void pll_power_on(void __iomem *base)
{
	setbits_le32(base + PLL_CFG0, PLL_CFG0_PU_SFREG);
	udelay(3);
	setbits_le32(base + PLL_CFG0, PLL_CFG0_PU);
	udelay(3);

	setbits_le32(base + PLL_CFG0, PLL_CFG0_SDM_RSTB);
	udelay(2);
	clrbits_le32(base + PLL_CFG0, PLL_CFG0_SDM_RSTB);
	udelay(2);
	setbits_le32(base + PLL_CFG0, PLL_CFG0_SDM_RSTB);

	setbits_le32(base + PLL_CFG0, PLL_CFG0_FBDV_RSTB);
	udelay(2);
	clrbits_le32(base + PLL_CFG0, PLL_CFG0_FBDV_RSTB);
	udelay(2);
	setbits_le32(base + PLL_CFG0, PLL_CFG0_FBDV_RSTB);
}

static void pll_init(const struct bl808_pll_cfg *cfg)
{
	void __iomem *base = cfg->base;
	bool wifi = base == WIFIPLL_BASE;

	pll_power_off(base);

	clrsetbits_le32(base + PLL_CFG1, PLL_CFG1_REFCLK_SEL | PLL_CFG1_REFDIV,
			FIELD_PREP(PLL_CFG1_REFCLK_SEL, cfg->refclk_sel) |
			cfg->cfg1);
	clrsetbits_le32(base + PLL_CFG2, PLL_CFG2_INT_FRAC_SW |
			PLL_CFG2_ICP_1U | PLL_CFG2_ICP_5U, cfg->cfg2);
	clrsetbits_le32(base + PLL_CFG3, PLL_CFG3_RZ | PLL_CFG3_CZ |
			PLL_CFG3_C3 | PLL_CFG3_R4_SHORT | PLL_CFG3_C4_EN,
			cfg->cfg3);
	clrsetbits_le32(base + PLL_CFG4, PLL_CFG4_SEL_SAMPLE_CLK, cfg->cfg4);
	clrsetbits_le32(base + PLL_CFG5, PLL_CFG5_VCO_SPEED, cfg->cfg5);
	clrsetbits_le32(base + PLL_CFG6, wifi ? WIFIPLL_CFG6_SDM_CTRL_HW |
			WIFIPLL_CFG6_SDM_BYPASS | WIFIPLL_CFG6_SDMIN :
			PLL_CFG6_SDM_BYPASS | PLL_CFG6_SDMIN, cfg->cfg6);

	pll_power_on(base);

	if (wifi)
		setbits_le32(base + PLL_CFG5, WIFIPLL_CFG5_VCO_DIV3_EN);
	setbits_le32(base + PLL_CFG8, cfg->cfg8);

	udelay(45);
}

/* UHSPLL clocks the PSRAM, its frequency in MHz is the data rate in Mbps */
void bl808_uhspll_init(unsigned int mbps)
{
	void __iomem *base = UHSPLL_BASE;
	u32 refdiv = mbps > 1400 ? 2 : 3;
	u32 vco_speed = mbps > 1400 ? 7 : 4;

	pll_power_off(base);

	clrsetbits_le32(base + PLL_CFG1, PLL_CFG1_REFCLK_SEL |
			PLL_CFG1_REFDIV | PLL_CFG1_EVEN_DIV_RATIO,
			FIELD_PREP(PLL_CFG1_REFDIV, refdiv) |
			FIELD_PREP(PLL_CFG1_EVEN_DIV_RATIO, mbps / 50) |
			PLL_CFG1_EVEN_DIV_EN);
	clrsetbits_le32(base + PLL_CFG4, PLL_CFG4_SEL_SAMPLE_CLK, 2);
	clrsetbits_le32(base + PLL_CFG5, PLL_CFG5_VCO_SPEED, vco_speed);
	clrsetbits_le32(base + PLL_CFG6, PLL_CFG6_SDMIN,
			FIELD_PREP(PLL_CFG6_SDMIN,
				   mbps * refdiv * BIT(11) / XTAL_MHZ));
	clrbits_le32(base + PLL_CFG9, UHSPLL_CFG9_SSC_EN);

	pll_power_on(base);
	udelay(45);
}

/* The time CSR counts at the CPU clock divided by this divider */
static void timebase_init(unsigned int cpu_mhz)
{
	void __iomem *reg = (void __iomem *)BL808_MM_MISC_BASE + MM_MISC_CPU_RTC;

	clrbits_le32(reg, CPU_RTC_EN);
	clrsetbits_le32(reg, CPU_RTC_DIV,
			FIELD_PREP(CPU_RTC_DIV, cpu_mhz / TIMEBASE_MHZ - 1));
	setbits_le32(reg, CPU_RTC_EN);
}

static void cpu_clk_set_div(unsigned int cpu_div, unsigned int bclk_div)
{
	void __iomem *base = (void __iomem *)BL808_MM_GLB_BASE;
	int timeout = 1024;

	clrsetbits_le32(base + MM_GLB_CLK_CPU,
			CLK_CPU_BCLK2X_DIV | CLK_CPU_CPU_DIV,
			FIELD_PREP(CLK_CPU_BCLK2X_DIV, bclk_div) |
			FIELD_PREP(CLK_CPU_CPU_DIV, cpu_div));
	setbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_BCLK2X_ACT_PULSE);

	/* Nothing can be printed yet, so go on in any case */
	while (timeout-- && !(readl(base + MM_GLB_CLK_CTRL_CPU) &
			      CLK_CTRL_CPU_BCLK2X_PROT_DONE))
		;
}

void bl808_clock_init(void)
{
	void __iomem *base = (void __iomem *)BL808_MM_GLB_BASE;

	/*
	 * Dividers can only be changed safely when running from the 32 MHz RC
	 * oscillator. Then run from XTAL until CPUPLL is ready.
	 */
	clrbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_XCLK_SEL_XTAL);
	clrbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_ROOT_SEL_PLL);
	cpu_clk_set_div(0, 0);
	setbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_XCLK_SEL_XTAL);
	timebase_init(XTAL_MHZ);

	/* M0 may run from WIFIPLL, so only touch it if it's off */
	if (!(readl(WIFIPLL_BASE + PLL_CFG0) & PLL_CFG0_PU))
		pll_init(&wifipll_cfg);
	else
		setbits_le32(WIFIPLL_BASE + PLL_CFG8, wifipll_cfg.cfg8);

	pll_init(&cpupll_cfg);

	/* CPU at 400 MHz, bus at 200 MHz */
	clrsetbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_CPU_CLK_SEL,
			FIELD_PREP(CLK_CTRL_CPU_CPU_CLK_SEL,
				   CPU_CLK_SEL_CPUPLL));
	clrbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_XCLK_SEL_XTAL);
	cpu_clk_set_div(0, 1);
	setbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_ROOT_SEL_PLL);
	setbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_XCLK_SEL_XTAL);
	timebase_init(CPUPLL_MHZ);

	/* The UARTs run from XTAL, that allows for exact 2 Mbaud */
	clrsetbits_le32(base + MM_GLB_CLK_CTRL_CPU, CLK_CTRL_CPU_UART_CLK_SEL,
			FIELD_PREP(CLK_CTRL_CPU_UART_CLK_SEL,
				   UART_CLK_SEL_XCLK));

	/* The same for the ones of the MCU domain, for the operating system */
	setbits_le32((void __iomem *)BL808_HBN_BASE + HBN_GLB,
		     HBN_GLB_UART_CLK_SEL_XCLK | HBN_GLB_XCLK_SEL_XTAL);
}
