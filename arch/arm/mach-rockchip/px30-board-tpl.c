// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2019 Rockchip Electronics Co., Ltd
 */

#include <debug_uart.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/sdram_px30.h>
#include <asm/arch-rockchip/timer.h>

void board_init_f(ulong dummy)
{
	int ret;

	/*
	 * Debug UART can be used from here if required:
	 *
	 * printch('a');
	 * printhex8(0x1234);
	 * printascii("string");
	 */
	if (CONFIG_IS_ENABLED(BANNER_PRINT))
		printascii("U-Boot TPL board init\n");

	rockchip_stimer_init();

	ret = sdram_init();
	if (ret)
		printascii("sdram_init failed\n");

	/* return to maskrom */
	back_to_bootrom(BROM_BOOT_NEXTSTAGE);
}
