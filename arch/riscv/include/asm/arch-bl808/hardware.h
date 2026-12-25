/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Bouffalo Lab BL808 registers used in early boot
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#ifndef __ASM_ARCH_BL808_HARDWARE_H
#define __ASM_ARCH_BL808_HARDWARE_H

/* This file is included by assembly code too, hence the bit numbers */

#define BL808_XIP_BASE			0x58000000
/* Offset in flash of what is mapped at BL808_XIP_BASE, see tools/bflbimage.c */
#define BL808_XIP_FLASH_OFFSET		0x1000

#define BL808_GLB_BASE			0x20000000
#define BL808_TZC_SEC_BASE		0x20005000
#define BL808_CCI_BASE			0x20008000
#define BL808_PDS_BASE			0x2000e000
#define BL808_HBN_BASE			0x2000f000
#define BL808_MM_MISC_BASE		0x30000000
#define BL808_MM_GLB_BASE		0x30007000
#define BL808_PSRAM_UHS_BASE		0x3000f000
#define BL808_DRAM_BASE			0x50000000

/* TZC_SEC: trust zone controller */
#define TZC_SEC_SF_GROUP		0x300
#define TZC_SEC_SF_GROUP_D0		0
#define TZC_SEC_PSRAMA_CTRL		0x380
#define TZC_SEC_PSRAMA_REGION0_EN	16

/* PDS: power down sleep */
#define PDS_CTL2			0x10
#define PDS_CTL2_FORCE_MM_PWR_OFF	1
#define PDS_CTL2_FORCE_MM_ISO_EN	5
#define PDS_CTL2_FORCE_MM_PDS_RST	9
#define PDS_CTL2_FORCE_MM_MEM_STBY	13
#define PDS_CTL2_FORCE_MM_GATE_CLK	17
#define PDS_CTL5			0x24
#define PDS_CTL5_GPIO_KEEP_EN		16

/* MM_MISC */
#define MM_MISC_CPU0_BOOT		0x00
#define MM_MISC_CPU_RTC			0x18

/* MM_GLB: clocks and resets of the multimedia domain */
#define MM_GLB_CLK_CTRL_CPU		0x00
#define MM_GLB_MMCPU0_CLK_EN		12
#define MM_GLB_CLK_CPU			0x04
#define MM_GLB_CLK_CTRL_PERI		0x10
#define MM_GLB_SW_SYS_RESET		0x40
#define MM_GLB_MMCPU0_RESET		8

#ifndef __ASSEMBLY__
void bl808_clock_init(void);
void bl808_uhspll_init(unsigned int mbps);
int bl808_psram_init(void);
#endif

#endif /* __ASM_ARCH_BL808_HARDWARE_H */
