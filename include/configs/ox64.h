/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#ifndef __OX64_H
#define __OX64_H

#include <asm/arch/hardware.h>

#define CFG_SYS_SDRAM_BASE		0x50000000

/* CONFIG_SPL_PAD_TO is an offset in flash, that is not mapped from its start */
#define CFG_SYS_UBOOT_BASE		(BL808_XIP_BASE + CONFIG_SPL_PAD_TO - \
					 BL808_XIP_FLASH_OFFSET)

/* Set up by SPL */
#define RISCV_MMODE_TIMER_FREQ		1000000
#define RISCV_SMODE_TIMER_FREQ		1000000

#define CFG_EXTRA_ENV_SETTINGS \
	"fdtfile=" CONFIG_DEFAULT_FDT_FILE "\0" \
	"kernel_addr_r=0x50200000\0" \
	"fdt_addr_r=0x51e00000\0" \
	"fdtoverlay_addr_r=0x51ec0000\0" \
	"scriptaddr=0x51e80000\0" \
	"pxefile_addr_r=0x51f00000\0" \
	"kernel_comp_addr_r=0x52000000\0" \
	"kernel_comp_size=0x01000000\0" \
	"ramdisk_addr_r=0x53000000\0"

#endif /* __OX64_H */
