// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2023 TEKVOX, Inc.
 */

#include <env.h>
#include <init.h>
#include <asm/arch/clock.h>
#include <asm/arch/imx-regs.h>
#include <asm/arch/sys_proto.h>
#include <asm/global_data.h>
#include <asm/io.h>

DECLARE_GLOBAL_DATA_PTR;

int dram_init(void)
{
	gd->ram_size = imx_ddr_size();

	return 0;
}

static int setup_fec_clocks(void)
{
	struct iomuxc *const iomuxc_regs = (struct iomuxc *)IOMUXC_BASE_ADDR;
	int ret;

	if (IS_ENABLED(CONFIG_TARGET_TEKVOX_TEK4PRO)) {
		/*
		 * Use external 50MHz oscillator as REF_CLK1 input for ENET1,
		 * set gpr1[13], clear gpr1[17].
		 */
		clrsetbits_le32(&iomuxc_regs->gpr[1], IOMUX_GPR1_FEC1_MASK,
				IOMUX_GPR1_FEC1_CLOCK_MUX2_SEL_MASK);
	}

	/*
	 * Use external 50MHz oscillator as REF_CLK2 input for ENET2,
	 * set gpr1[14], clear gpr1[18].
	 */
	clrsetbits_le32(&iomuxc_regs->gpr[1], IOMUX_GPR1_FEC2_MASK,
			IOMUX_GPR1_FEC2_CLOCK_MUX2_SEL_MASK);

	ret = enable_fec_anatop_clock(1, ENET_50MHZ);
	if (ret)
		return ret;

	enable_enet_clk(1);

	return 0;
}

int board_init(void)
{
	/* A failure here only affects Ethernet, so don't stop the boot */
	if (IS_ENABLED(CONFIG_FEC_MXC) && setup_fec_clocks())
		printf("Failed to set up the Ethernet clocks\n");

	return 0;
}

int board_late_init(void)
{
	/* Wait for the image to be flashed if loaded by the serial downloader */
	if (is_boot_from_usb()) {
		env_set("bootcmd", "run bootcmd_mfg");
		env_set("bootdelay", "0");
	}

	return 0;
}
