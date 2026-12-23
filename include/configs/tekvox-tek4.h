/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Copyright (C) 2023 Giulio Benetti <giulio.benetti+tekvox@benettiengineering.com>
 */

#ifndef __TEKVOX_TEK4_CONFIG_H
#define __TEKVOX_TEK4_CONFIG_H

#include "mx6_common.h"

#define PHYS_SDRAM		MMDC0_ARB_BASE_ADDR
#define CFG_SYS_SDRAM_BASE	PHYS_SDRAM
#define CFG_SYS_INIT_RAM_ADDR	IRAM_BASE_ADDR
#define CFG_SYS_INIT_RAM_SIZE	IRAM_SIZE

#endif /* __TEKVOX_TEK4_CONFIG_H */
