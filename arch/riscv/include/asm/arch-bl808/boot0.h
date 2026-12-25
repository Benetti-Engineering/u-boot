/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * First instructions of the SPL on Bouffalo Lab BL808
 *
 * The boot ROM runs on the M0 core, a 32-bit T-Head E907, and jumps to the
 * start of the image, which is mapped from flash at BL808_XIP_BASE. U-Boot
 * runs on the D0 core instead, a 64-bit T-Head C906 which is held in reset.
 * M0 releases D0 with the very same address as reset vector and goes to sleep,
 * then D0 copies the SPL to SRAM and continues from there.
 *
 * So this code is executed by both cores. It must be position independent, and
 * it can only use instructions having the same encoding and the same effect on
 * RV32I and RV64I: no compressed instructions, no "li" and no "la", as these
 * may expand to RV64-only instructions. "lla" always is an auipc and an addi.
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#ifndef __ASM_ARCH_BL808_BOOT0_H
#define __ASM_ARCH_BL808_BOOT0_H

#include <asm/arch/hardware.h>

#ifdef __ASSEMBLY__

/* Load a 32-bit constant, bit 31 must be clear */
.macro bl808_li reg, val
	lui	\reg, %hi(\val)
	addi	\reg, \reg, %lo(\val)
.endm

/* Spin for some hundreds of us at 320 MHz, longer if slower */
.macro bl808_delay
	lui	t2, 0x20
771:
	addi	t2, t2, -1
	bnez	t2, 771b
.endm

.macro bl808_clrbit base, off, bit
	lw	t1, \off(\base)
	lui	t2, %hi(1 << \bit)
	addi	t2, t2, %lo(1 << \bit)
	or	t1, t1, t2
	xor	t1, t1, t2
	sw	t1, \off(\base)
	fence
.endm

.macro bl808_setbit base, off, bit
	lw	t1, \off(\base)
	lui	t2, %hi(1 << \bit)
	addi	t2, t2, %lo(1 << \bit)
	or	t1, t1, t2
	sw	t1, \off(\base)
	fence
.endm

.macro bl808_boot0
	.option push
	.option norvc
	.option norelax

	csrw	mie, zero

	/* The top bit of misa is only set if XLEN is 64 */
	csrr	t0, misa
	bltz	t0, 772f

	/*
	 * M0: power up the multimedia domain. This is a no-op if the boot ROM
	 * already did it, as asked for in the boot header.
	 */
	bl808_li a0, BL808_PDS_BASE
	bl808_clrbit a0, PDS_CTL2, PDS_CTL2_FORCE_MM_PWR_OFF
	bl808_delay
	bl808_clrbit a0, PDS_CTL2, PDS_CTL2_FORCE_MM_ISO_EN
	bl808_delay
	bl808_clrbit a0, PDS_CTL2, PDS_CTL2_FORCE_MM_GATE_CLK
	bl808_delay
	bl808_clrbit a0, PDS_CTL2, PDS_CTL2_FORCE_MM_MEM_STBY
	bl808_delay
	bl808_clrbit a0, PDS_CTL2, PDS_CTL2_FORCE_MM_PDS_RST
	bl808_delay

	/* Let D0 see the same flash mapping as M0 */
	bl808_li a0, BL808_TZC_SEC_BASE
	bl808_clrbit a0, TZC_SEC_SF_GROUP, TZC_SEC_SF_GROUP_D0

	/* Reset D0 and start it from here */
	bl808_li a0, BL808_MM_GLB_BASE
	bl808_clrbit a0, MM_GLB_CLK_CTRL_CPU, MM_GLB_MMCPU0_CLK_EN
	bl808_delay
	bl808_setbit a0, MM_GLB_SW_SYS_RESET, MM_GLB_MMCPU0_RESET
	bl808_delay
	bl808_li a1, BL808_MM_MISC_BASE
	bl808_li a2, BL808_XIP_BASE
	sw	a2, MM_MISC_CPU0_BOOT(a1)
	fence
	bl808_setbit a0, MM_GLB_CLK_CTRL_CPU, MM_GLB_MMCPU0_CLK_EN
	bl808_delay
	bl808_clrbit a0, MM_GLB_SW_SYS_RESET, MM_GLB_MMCPU0_RESET

	/* No interrupt is enabled, so never wake up */
771:
	wfi
	j	771b

772:
	/* D0: copy the SPL to its link address, unless it's already there */
	lla	a0, _start
	bl808_li a1, CONFIG_SPL_TEXT_BASE
	beq	a0, a1, 773f
	sub	a3, a1, a0
	bl808_li a2, CONFIG_SPL_MAX_SIZE
	add	a2, a2, a1
774:
	lw	t0, 0(a0)
	sw	t0, 0(a1)
	addi	a0, a0, 4
	addi	a1, a1, 4
	bltu	a1, a2, 774b
	fence
	fence.i

	/* Continue in the copy */
	lla	a0, 773f
	add	a0, a0, a3
	jr	a0
773:
	.option pop
.endm

#define RISCV_SOC_BOOT0_HOOK	bl808_boot0

#endif /* __ASSEMBLY__ */

#endif /* __ASM_ARCH_BL808_BOOT0_H */
