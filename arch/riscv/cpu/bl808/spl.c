// SPDX-License-Identifier: GPL-2.0+
/*
 * SPL of Bouffalo Lab BL808, running on the D0 core
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <asm/arch/hardware.h>
#include <asm/csr.h>
#include <asm/io.h>
#include <asm/sections.h>
#include <asm/spl.h>
#include <asm/system.h>
#include <init.h>
#include <linux/bitops.h>
#include <spl.h>

/* T-Head C906 specific CSRs */
#define CSR_MXSTATUS			0x7c0
#define  CSR_MXSTATUS_THEADISAEE	BIT(22)
#define  CSR_MXSTATUS_CLINTEE		BIT(17)
#define  CSR_MXSTATUS_UCME		BIT(16)
#define  CSR_MXSTATUS_MM		BIT(15)
#define CSR_MHCR			0x7c1
#define  CSR_MHCR_BTB			BIT(6)
#define  CSR_MHCR_BPE			BIT(5)
#define  CSR_MHCR_RS			BIT(4)
#define  CSR_MHCR_WB			BIT(3)
#define  CSR_MHCR_WA			BIT(2)
#define  CSR_MHCR_DE			BIT(1)
#define  CSR_MHCR_IE			BIT(0)
#define CSR_MCOR			0x7c2
#define  CSR_MCOR_BTB_INV		BIT(17)
#define  CSR_MCOR_BHT_INV		BIT(16)
#define  CSR_MCOR_CACHE_INV		BIT(4)
#define  CSR_MCOR_CACHE_SEL(x)		(x)
#define CSR_MHINT			0x7c5
#define  CSR_MHINT_ICACHE_PREF		BIT(8)
#define  CSR_MHINT_DCACHE_PREF		BIT(2)

void harts_early_init(void)
{
	csr_write(CSR_MCOR, CSR_MCOR_BTB_INV | CSR_MCOR_BHT_INV |
			    CSR_MCOR_CACHE_INV | CSR_MCOR_CACHE_SEL(3));

	/*
	 * Allow for the T-Head cache instructions, for S-mode too, and for the
	 * CLINT registers that raise interrupts to S-mode.
	 */
	csr_set(CSR_MXSTATUS, CSR_MXSTATUS_THEADISAEE | CSR_MXSTATUS_CLINTEE |
			      CSR_MXSTATUS_UCME | CSR_MXSTATUS_MM);

	/* The data cache stays disabled until the PSRAM is tested */
	csr_write(CSR_MHINT, CSR_MHINT_ICACHE_PREF | CSR_MHINT_DCACHE_PREF);
	csr_write(CSR_MHCR, CSR_MHCR_BTB | CSR_MHCR_BPE | CSR_MHCR_RS |
			    CSR_MHCR_IE);
}

u32 spl_boot_device(void)
{
	return BOOT_DEVICE_NOR;
}

void board_init_f(ulong dummy)
{
	int ret;

	bl808_clock_init();

	ret = spl_early_init();
	if (ret)
		panic("spl_early_init() failed: %d\n", ret);

	ret = riscv_cpu_setup();
	if (ret)
		panic("CPU setup failed: %d\n", ret);

	board_early_init_f();
	preloader_console_init();

	ret = bl808_psram_init();
	if (ret)
		panic("PSRAM init failed: %d\n", ret);

	csr_set(CSR_MHCR, CSR_MHCR_WB | CSR_MHCR_WA | CSR_MHCR_DE);
}
