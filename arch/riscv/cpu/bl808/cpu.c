// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <cpu_func.h>

int cleanup_before_linux(void)
{
	flush_dcache_all();
	invalidate_icache_all();

	return 0;
}
