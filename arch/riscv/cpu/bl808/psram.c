// SPDX-License-Identifier: GPL-2.0+
/*
 * Setup of the 64 MiB UHS PSRAM embedded in Bouffalo Lab BL808
 *
 * The reference manual describes neither the controller nor its PHY, so the values
 * and the sequence are those used by the vendor SDK.
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <asm/arch/hardware.h>
#include <asm/io.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/errno.h>
#include <linux/iopoll.h>
#include <linux/kernel.h>
#include <linux/sizes.h>
#include <stdio.h>

#define GLB_LDO12UHS			((void __iomem *)BL808_GLB_BASE + 0x6d0)
#define  GLB_LDO12UHS_VOUT_SEL		GENMASK(23, 20)
#define  GLB_LDO12UHS_PU		BIT(0)

/* Controller */
#define UHS_BASIC			0x00
#define  UHS_BASIC_LINEAR_BND_B		GENMASK(31, 28)
#define   UHS_LINEAR_BND_2K		0xb
#define  UHS_BASIC_ADDRMB_MSK		GENMASK(23, 16)
#define  UHS_BASIC_MODE_REG		GENMASK(15, 8)
#define  UHS_BASIC_CONFIG_GNT		BIT(3)
#define  UHS_BASIC_CONFIG_REQ		BIT(2)
#define  UHS_BASIC_AF_EN		BIT(1)
#define  UHS_BASIC_INIT_EN		BIT(0)
#define UHS_CMD				0x04
#define  UHS_CMD_REGR_DATA		GENMASK(31, 24)
#define  UHS_CMD_REGR_DONE		BIT(12)
#define  UHS_CMD_REGW_DONE		BIT(11)
#define  UHS_CMD_REGR_PULSE		BIT(4)
#define  UHS_CMD_REGW_PULSE		BIT(3)
#define  UHS_CMD_GLBR_PULSE		BIT(0)
#define UHS_MANUAL			0x0c
#define  UHS_MANUAL_PCK_T_DIV		GENMASK(31, 24)
#define UHS_AUTO_FRESH_1		0x10
#define UHS_AUTO_FRESH_2		0x14
#define  UHS_AUTO_FRESH_2_REFI		GENMASK(15, 0)
#define UHS_AUTO_FRESH_4		0x1c
#define  UHS_AUTO_FRESH_4_BUST		GENMASK(6, 0)
#define UHS_PSRAM_CONFIGURE		0x20
#define  UHS_PSRAM_CONFIGURE_DRIVE	GENMASK(7, 4)
#define  UHS_PSRAM_CONFIGURE_LATENCY	GENMASK(2, 0)
#define UHS_TIMING_CTRL			0x30

/* PHY */
#define PHY_CFG_00			0x100
#define  PHY_CFG_00_CEN_DLY_DRV		GENMASK(31, 28)
#define  PHY_CFG_00_CK_DLY_DRV		GENMASK(19, 16)
#define PHY_CFG_04			0x104
/* One register every two data lines */
#define PHY_CFG_DQ(n)			(0x108 + (n) * 4)
#define  PHY_CFG_DQ_DRV			(GENMASK(31, 28) | GENMASK(15, 12))
#define  PHY_CFG_DQ_DRV_VAL(x)		((x) << 28 | (x) << 12)
#define  PHY_CFG_DQ_RX			(GENMASK(27, 24) | GENMASK(11, 8))
#define  PHY_CFG_DQ_RX_VAL(x)		((x) << 24 | (x) << 8)
/* One register for each strobe */
#define PHY_CFG_DQS(n)			(0x128 + (n) * 4)
#define  PHY_CFG_DQS_DIFF_RX		GENMASK(31, 28)
#define  PHY_CFG_DQS_DRV		GENMASK(27, 24)
#define PHY_CFG_30			0x130
#define  PHY_CFG_30_ODT_SEL		GENMASK(31, 28)
#define  PHY_CFG_30_OE_CTRL_HW		BIT(27)
#define  PHY_CFG_30_VREF_MODE		BIT(26)
#define  PHY_CFG_30_OE_TIMER		GENMASK(25, 24)
#define  PHY_CFG_30_RL_ANA		GENMASK(22, 20)
#define  PHY_CFG_30_RL_DIG		GENMASK(19, 16)
#define  PHY_CFG_30_WL_ANA		GENMASK(14, 12)
#define  PHY_CFG_30_WL_DIG		GENMASK(10, 8)
#define  PHY_CFG_30_WL_DQ_ANA		GENMASK(6, 4)
#define  PHY_CFG_30_WL_DQ_DIG		GENMASK(2, 0)
#define PHY_CFG_34			0x134
#define PHY_CFG_38			0x138
#define PHY_CFG_3C			0x13c
#define PHY_CFG_40			0x140
#define  PHY_CFG_40_DMY1		GENMASK(23, 16)
#define  PHY_CFG_40_DMY0		GENMASK(15, 8)
#define PHY_CFG_44			0x144
#define PHY_CFG_48			0x148
#define  PHY_CFG_48_FORCE_FSM		BIT(19)
#define  PHY_CFG_48_PSRAM_TYPE		GENMASK(9, 8)
#define PHY_CFG_4C			0x14c
#define  PHY_CFG_4C_ODT_SEL_HW		BIT(20)
#define PHY_CFG_50			0x150
#define  PHY_CFG_50_WL_CEN_ANA		GENMASK(26, 24)
#define  PHY_CFG_50_DQ_OE_DN_N		GENMASK(22, 20)
#define  PHY_CFG_50_DQ_OE_DN_P		GENMASK(18, 16)
#define  PHY_CFG_50_DQ_OE_MID_N		GENMASK(14, 12)
#define  PHY_CFG_50_DQ_OE_MID_P		GENMASK(10, 8)
#define  PHY_CFG_50_DQ_OE_UP_N		GENMASK(6, 4)
#define  PHY_CFG_50_DQ_OE_UP_P		GENMASK(2, 0)

/* Mode register 0: latency code for 1066 MHz and 40 Ohm drive strength */
#define MR0				0
#define MR0_LATENCY_1066M		3
#define MR0_DRIVE_40R			2
#define MR0_VAL				(MR0_DRIVE_40R << 3 | MR0_LATENCY_1066M)

struct bl808_psram_timing {
	unsigned int mbps;
	u32 timing_ctrl;
	u32 pck_t_div;
	/* PHY_CFG_34, 38, 3C and 44 */
	u32 phy[4];
};

/* Used until the device is told to work at full speed */
static const struct bl808_psram_timing timing_1400 = {
	.mbps = 1400,
	.timing_ctrl = 0x1202000b,
	.pck_t_div = 2,
	.phy = { 0x09020303, 0x040c0313, 0x07d11515, 0x060f050c },
};

static const struct bl808_psram_timing timing_2000 = {
	.mbps = 2000,
	.timing_ctrl = 0x1a03000f,
	.pck_t_div = 4,
	.phy = { 0x0b030404, 0x050e0418, 0x0a6a1c1c, 0x07110710 },
};

static void __iomem * const uhs = (void __iomem *)BL808_PSRAM_UHS_BASE;

static void phy_set_read_latency(unsigned int rl)
{
	clrsetbits_le32(uhs + PHY_CFG_30, PHY_CFG_30_RL_ANA | PHY_CFG_30_RL_DIG,
			FIELD_PREP(PHY_CFG_30_RL_ANA, rl % 4) |
			FIELD_PREP(PHY_CFG_30_RL_DIG, rl / 4));
	udelay(50);
}

static void phy_set_write_latency(unsigned int wl)
{
	clrsetbits_le32(uhs + PHY_CFG_30, PHY_CFG_30_WL_ANA |
			PHY_CFG_30_WL_DIG | PHY_CFG_30_WL_DQ_ANA |
			PHY_CFG_30_WL_DQ_DIG,
			FIELD_PREP(PHY_CFG_30_WL_ANA, wl % 4) |
			FIELD_PREP(PHY_CFG_30_WL_DIG, wl / 4) |
			FIELD_PREP(PHY_CFG_30_WL_DQ_ANA, (wl + 1) % 4) |
			FIELD_PREP(PHY_CFG_30_WL_DQ_DIG, (wl + 1) / 4));
	udelay(50);
}

/* Clock and chip enable have to follow the delay of the data lines */
static void phy_set_dq_drv(unsigned int dly)
{
	int i;

	clrsetbits_le32(uhs + PHY_CFG_04, PHY_CFG_DQ_DRV,
			PHY_CFG_DQ_DRV_VAL(dly));
	for (i = 0; i < 8; i++)
		clrsetbits_le32(uhs + PHY_CFG_DQ(i), PHY_CFG_DQ_DRV,
				PHY_CFG_DQ_DRV_VAL(dly));

	clrsetbits_le32(uhs + PHY_CFG_00,
			PHY_CFG_00_CK_DLY_DRV | PHY_CFG_00_CEN_DLY_DRV,
			FIELD_PREP(PHY_CFG_00_CK_DLY_DRV, dly + 4) |
			FIELD_PREP(PHY_CFG_00_CEN_DLY_DRV, dly + 1));
	udelay(50);
}

static void phy_set_dq_rx(unsigned int dly)
{
	int i;

	for (i = 0; i < 8; i++)
		clrsetbits_le32(uhs + PHY_CFG_DQ(i), PHY_CFG_DQ_RX,
				PHY_CFG_DQ_RX_VAL(dly));
	udelay(10);
}

static void phy_set_dqs_drv(unsigned int dly)
{
	int i;

	for (i = 0; i < 2; i++)
		clrsetbits_le32(uhs + PHY_CFG_DQS(i), PHY_CFG_DQS_DRV,
				FIELD_PREP(PHY_CFG_DQS_DRV, dly));
	udelay(10);
}

static void phy_set_dqs_rx(unsigned int dly)
{
	int i;

	for (i = 0; i < 2; i++)
		clrsetbits_le32(uhs + PHY_CFG_DQS(i), PHY_CFG_DQS_DIFF_RX,
				FIELD_PREP(PHY_CFG_DQS_DIFF_RX, dly));
	udelay(10);
}

static void phy_set_timing(const struct bl808_psram_timing *t)
{
	clrsetbits_le32(uhs + PHY_CFG_30, PHY_CFG_30_ODT_SEL,
			PHY_CFG_30_OE_CTRL_HW | PHY_CFG_30_VREF_MODE |
			PHY_CFG_30_OE_TIMER);
	writel(t->phy[0], uhs + PHY_CFG_34);
	writel(t->phy[1], uhs + PHY_CFG_38);
	writel(t->phy[2], uhs + PHY_CFG_3C);
	writel(t->phy[3], uhs + PHY_CFG_44);
	clrsetbits_le32(uhs + PHY_CFG_50, PHY_CFG_50_WL_CEN_ANA,
			FIELD_PREP(PHY_CFG_50_WL_CEN_ANA, 1));
	udelay(100);
}

static void phy_init(void)
{
	static const u32 defaults[] = {
		/* CEN and CK, DM */
		0x802b0200, 0x60206020,
		/* DQ */
		0x70027002, 0x70027002, 0x70027002, 0x70027002,
		0x70027002, 0x70027002, 0x70027002, 0x70027002,
		/* DQS */
		0x26000000, 0x26000006,
	};
	int i;

	/* The PHY is supplied by an internal 1.2V LDO */
	setbits_le32(GLB_LDO12UHS, GLB_LDO12UHS_PU);
	udelay(300);
	clrsetbits_le32(GLB_LDO12UHS, GLB_LDO12UHS_VOUT_SEL,
			FIELD_PREP(GLB_LDO12UHS_VOUT_SEL, 5));
	udelay(250);

	/* Keep CEN, CK and CKN still while switching the supply */
	clrbits_le32(uhs + PHY_CFG_50,
		     PHY_CFG_50_DQ_OE_MID_N | PHY_CFG_50_DQ_OE_MID_P);
	udelay(10);
	clrsetbits_le32(uhs + PHY_CFG_40, PHY_CFG_40_DMY1 | PHY_CFG_40_DMY0,
			FIELD_PREP(PHY_CFG_40_DMY1, 0xfc) |
			FIELD_PREP(PHY_CFG_40_DMY0, 0x01));
	udelay(10);

	for (i = 0; i < ARRAY_SIZE(defaults); i++)
		writel(defaults[i], uhs + PHY_CFG_00 + i * 4);

	clrsetbits_le32(uhs + PHY_CFG_30, PHY_CFG_30_ODT_SEL,
			PHY_CFG_30_VREF_MODE | PHY_CFG_30_OE_TIMER);
	clrsetbits_le32(uhs + PHY_CFG_48, PHY_CFG_48_PSRAM_TYPE,
			FIELD_PREP(PHY_CFG_48_PSRAM_TYPE, 2));
	clrbits_le32(uhs + PHY_CFG_4C, PHY_CFG_4C_ODT_SEL_HW);
	clrsetbits_le32(uhs + PHY_CFG_50,
			PHY_CFG_50_DQ_OE_DN_N | PHY_CFG_50_DQ_OE_DN_P |
			PHY_CFG_50_DQ_OE_UP_N | PHY_CFG_50_DQ_OE_UP_P,
			FIELD_PREP(PHY_CFG_50_DQ_OE_DN_N, 3) |
			FIELD_PREP(PHY_CFG_50_DQ_OE_DN_P, 3) |
			FIELD_PREP(PHY_CFG_50_DQ_OE_UP_N, 3) |
			FIELD_PREP(PHY_CFG_50_DQ_OE_UP_P, 3));
	udelay(200);

	/* Switch to the LDO, then release CEN, CK and CKN */
	clrsetbits_le32(uhs + PHY_CFG_40, PHY_CFG_40_DMY1,
			FIELD_PREP(PHY_CFG_40_DMY1, 0xcc));
	udelay(200);
	clrsetbits_le32(uhs + PHY_CFG_40, PHY_CFG_40_DMY1 | PHY_CFG_40_DMY0,
			FIELD_PREP(PHY_CFG_40_DMY1, 0xcf));
	udelay(10);
	clrsetbits_le32(uhs + PHY_CFG_50,
			PHY_CFG_50_DQ_OE_MID_N | PHY_CFG_50_DQ_OE_MID_P,
			FIELD_PREP(PHY_CFG_50_DQ_OE_MID_N, 3) |
			FIELD_PREP(PHY_CFG_50_DQ_OE_MID_P, 3));
	udelay(10);
}

static void psram_set_speed(const struct bl808_psram_timing *t)
{
	bl808_uhspll_init(t->mbps);

	writel(t->timing_ctrl, uhs + UHS_TIMING_CTRL);
	phy_init();
	udelay(150);

	/* 4096 refreshes every 32 ms, good up to 85 C */
	clrsetbits_le32(uhs + UHS_MANUAL, UHS_MANUAL_PCK_T_DIV,
			FIELD_PREP(UHS_MANUAL_PCK_T_DIV, t->pck_t_div));
	writel(0x16e360, uhs + UHS_AUTO_FRESH_1);
	clrsetbits_le32(uhs + UHS_AUTO_FRESH_2, UHS_AUTO_FRESH_2_REFI,
			FIELD_PREP(UHS_AUTO_FRESH_2_REFI, 370));
	clrsetbits_le32(uhs + UHS_AUTO_FRESH_4, UHS_AUTO_FRESH_4_BUST,
			FIELD_PREP(UHS_AUTO_FRESH_4_BUST, 5));

	clrsetbits_le32(uhs + UHS_BASIC,
			UHS_BASIC_LINEAR_BND_B | UHS_BASIC_ADDRMB_MSK,
			FIELD_PREP(UHS_BASIC_LINEAR_BND_B, UHS_LINEAR_BND_2K) |
			FIELD_PREP(UHS_BASIC_ADDRMB_MSK, SZ_64M / SZ_1M - 1) |
			UHS_BASIC_AF_EN);
	setbits_le32(uhs + UHS_BASIC, UHS_BASIC_INIT_EN);

	phy_set_timing(t);
}

static void psram_reset(void)
{
	setbits_le32(uhs + UHS_BASIC, UHS_BASIC_CONFIG_REQ);
	udelay(10);
	setbits_le32(uhs + UHS_CMD, UHS_CMD_GLBR_PULSE);
	udelay(100);
	clrbits_le32(uhs + UHS_BASIC, UHS_BASIC_CONFIG_REQ);
	udelay(100);
}

static int psram_mode_reg_cmd(unsigned int reg, u32 pulse, u32 done)
{
	u32 val;
	int ret;

	clrsetbits_le32(uhs + UHS_BASIC, UHS_BASIC_MODE_REG,
			FIELD_PREP(UHS_BASIC_MODE_REG, reg) |
			UHS_BASIC_CONFIG_REQ);
	ret = readl_poll_timeout(uhs + UHS_BASIC, val,
				 val & UHS_BASIC_CONFIG_GNT, 2000);
	if (!ret) {
		setbits_le32(uhs + UHS_CMD, pulse);
		ret = readl_poll_timeout(uhs + UHS_CMD, val, val & done, 2000);
	}
	clrbits_le32(uhs + UHS_BASIC, UHS_BASIC_CONFIG_REQ);
	udelay(10);

	return ret;
}

static int psram_mode_reg_read(unsigned int reg)
{
	int ret;

	/* Nothing else must be going on, as this fails with wrong delays */
	clrbits_le32(uhs + UHS_BASIC, UHS_BASIC_AF_EN);
	udelay(50);
	setbits_le32(uhs + PHY_CFG_48, PHY_CFG_48_FORCE_FSM);
	udelay(50);

	ret = psram_mode_reg_cmd(reg, UHS_CMD_REGR_PULSE, UHS_CMD_REGR_DONE);
	if (!ret)
		ret = FIELD_GET(UHS_CMD_REGR_DATA, readl(uhs + UHS_CMD));

	clrbits_le32(uhs + PHY_CFG_48, PHY_CFG_48_FORCE_FSM);
	udelay(50);
	setbits_le32(uhs + UHS_BASIC, UHS_BASIC_AF_EN);
	udelay(50);

	return ret;
}

/* Write MR0 with the given delays, then look for a way to read it back */
static int psram_try_mode_reg(unsigned int wl, unsigned int rl,
			      unsigned int wdqs)
{
	unsigned int dly;
	int ret;

	phy_set_dqs_drv(wdqs);
	phy_set_write_latency(wl);
	phy_set_timing(&timing_1400);

	clrsetbits_le32(uhs + UHS_PSRAM_CONFIGURE,
			UHS_PSRAM_CONFIGURE_DRIVE | UHS_PSRAM_CONFIGURE_LATENCY,
			FIELD_PREP(UHS_PSRAM_CONFIGURE_DRIVE, MR0_DRIVE_40R) |
			FIELD_PREP(UHS_PSRAM_CONFIGURE_LATENCY,
				   MR0_LATENCY_1066M));
	ret = psram_mode_reg_cmd(MR0, UHS_CMD_REGW_PULSE, UHS_CMD_REGW_DONE);
	if (ret)
		return ret;

	/* From now on the device has the latencies of the full speed */
	phy_set_timing(&timing_2000);
	phy_set_read_latency(rl);

	phy_set_dq_rx(0);
	for (dly = 0; dly < 16; dly++) {
		phy_set_dqs_rx(dly);
		if (psram_mode_reg_read(MR0) == MR0_VAL)
			return 0;
	}

	phy_set_dqs_rx(0);
	for (dly = 0; dly < 16; dly++) {
		phy_set_dq_rx(dly);
		if (psram_mode_reg_read(MR0) == MR0_VAL)
			return 0;
	}

	return -EIO;
}

/*
 * The mode register has to be written before knowing the right delays for this
 * specific device, so try them all. The most likely ones come first.
 */
static int psram_set_latency(void)
{
	static const u8 wls[] = { 9, 8, 10, 7, 11, 6 };
	static const u8 wdqs[] = { 0, 5, 11 };
	unsigned int rl, i, j, dqs;

	for (rl = 36; rl <= 40; rl++) {
		for (i = 0; i < ARRAY_SIZE(wls); i++) {
			for (j = 0; j < ARRAY_SIZE(wdqs); j++) {
				phy_set_dq_drv(wdqs[j]);
				for (dqs = 0; dqs < 16; dqs++) {
					if (!psram_try_mode_reg(wls[i], rl, dqs))
						return 0;
				}
			}
		}
	}

	return -EIO;
}

/* Write everything before reading, so that aliases are detected too */
static int psram_test(void)
{
	static const u32 patterns[] = { 0x00000000, 0x5555aaaa };
	void __iomem *base = (void __iomem *)BL808_DRAM_BASE;
	unsigned long off;
	int i, j;

	for (i = 0; i < ARRAY_SIZE(patterns); i++) {
		for (off = 0; off < SZ_64M; off += SZ_1M)
			for (j = 0; j < SZ_1K; j += 4)
				writel((off + j) ^ (j & 4 ? ~patterns[i] :
						    patterns[i]),
				       base + off + j);

		for (off = 0; off < SZ_64M; off += SZ_1M)
			for (j = 0; j < SZ_1K; j += 4)
				if (readl(base + off + j) !=
				    (u32)((off + j) ^ (j & 4 ? ~patterns[i] :
						       patterns[i])))
					return -EIO;
	}

	return 0;
}

int bl808_psram_init(void)
{
	int ret;

	psram_set_speed(&timing_1400);
	phy_set_write_latency(9);
	phy_set_read_latency(30);
	psram_reset();

	ret = psram_set_latency();
	if (ret) {
		printf("PSRAM: device not responding\n");
		return ret;
	}

	psram_set_speed(&timing_2000);

	/* Typical delays at this speed, as given by the vendor */
	phy_set_read_latency(39);
	phy_set_dqs_rx(3);
	phy_set_dq_rx(0);
	phy_set_write_latency(13);
	phy_set_dq_drv(5);
	phy_set_dqs_drv(4);

	/* Region 0 of the trust zone controller denies access by default */
	clrbits_le32((void __iomem *)BL808_TZC_SEC_BASE + TZC_SEC_PSRAMA_CTRL,
		     BIT(TZC_SEC_PSRAMA_REGION0_EN));

	ret = psram_test();
	if (ret)
		printf("PSRAM: memory test failed\n");

	return ret;
}
