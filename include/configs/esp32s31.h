/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Board-specific U-Boot config header for ESP32-S31.
 *
 * Copyright (C) 2026, Espressif Systems (Shanghai) CO LTD
 */

#ifndef __ESP32S31_CONFIG_H
#define __ESP32S31_CONFIG_H

/*
 * SPL reads the FIT from the flash XIP window (mapped by the SPL
 * before load; see board/espressif/esp32s31/spl_flash.c).
 */
#define CFG_SYS_UBOOT_BASE     0x40000000

/*
 * Boot from the first partition of the SD card: a FIT with the kernel and
 * its device tree, loaded above the 8 MiB the kernel is copied to and below
 * the top of the bootm area, where the device tree is relocated.
 */
#ifdef CONFIG_CMD_MMC
#define ESP32S31_SD_ENV_SETTINGS \
	"fit_addr_r=0x50800000\0" \
	"fitfile=fitImage\0" \
	"sdboot=if mmc dev 0; then " \
		"if load mmc 0:1 ${fit_addr_r} ${fitfile}; then " \
			"setenv bootargs_default ${bootargssd}; " \
			"bootm ${fit_addr_r}#conf-1; " \
		"fi; " \
	"fi\0"
#else
#define ESP32S31_SD_ENV_SETTINGS
#endif

/*
 * Keep bootm and booti allocations in the first 16 MiB of PSRAM, which is
 * available on both supported board variants.
 */
#define CFG_EXTRA_ENV_SETTINGS \
	"bootm_low=0x50000000\0" \
	"bootm_size=0x1000000\0" \
	"kernel_addr=0x40400000\0" \
	"fdt_addr=0x40200000\0" \
	"bootargsnor=earlycon=sbi console=ttyS0 " \
		"root=mtd:rootfs rootfstype=jffs2 rw swiotlb=128\0" \
	"bootargsxip=earlycon=sbi console=ttyS0 " \
		"root=mtd:rootfs rootfstype=cramfs ro swiotlb=128\0" \
	"bootargssd=earlycon=sbi console=ttyS0 " \
		"root=/dev/mmcblk0p2 rootfstype=ext4 rootwait rw " \
		"swiotlb=128\0" \
	"fitboot=setenv bootargs_default ${bootargsnor}; " \
		"bootm ${kernel_addr}#conf-1\0" \
	"xipboot=setenv bootargs_default ${bootargsxip}; " \
		"booti ${kernel_addr} - ${fdt_addr}\0" \
	"norboot=if iminfo ${kernel_addr}; then run fitboot; " \
		"else run xipboot; fi\0" \
	ESP32S31_SD_ENV_SETTINGS

#endif /* __ESP32S31_CONFIG_H */
