/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Configuration settings for the Synaptics sl2619 RDK board.
 *
 * Copyright 2026 Synaptics Incorporated
 */

#ifndef __SYNAPTICS_SL2619_H
#define __SYNAPTICS_SL2619_H

#define GICD_BASE 0xf7e59000
#define GICC_BASE 0xf7e5a000

#define CFG_EXTRA_ENV_SETTINGS \
		"kernel_addr_r=0x10000000\0" \
		"fdt_addr_r=0x17c00000\0" \
		"ramdisk_addr_r=0x18000000\0" \
		"scriptaddr=0x0f000000\0" \
		"pxefile_addr_r=0x0f100000\0" \
		"ethact=gmac1\0" \
		"serverip=192.168.7.1\0" \
		"ipaddr=192.168.7.100\0" \
		"\0"

#endif /* __SYNAPTICS_SL2619_H */
