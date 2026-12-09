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
		"ethact=gmac1\0" \
		"serverip=192.168.7.1\0" \
		"ipaddr=192.168.7.100\0" \
		"\0"

#endif /* __SYNAPTICS_SL2619_H */
