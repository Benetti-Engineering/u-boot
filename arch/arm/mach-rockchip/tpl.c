// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2019 Rockchip Electronics Co., Ltd
 */

#include <bootstage.h>
#include <debug_uart.h>
#include <dm.h>
#include <hang.h>
#include <init.h>
#include <log.h>
#include <ram.h>
#include <spl.h>
#include <timestamp.h>
#include <version.h>
#include <asm/io.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/timer.h>
#include <linux/bitops.h>

extern u32 debug_boot_args[];

int sdram_init(void);

__weak void tpl_board_init(void);

void board_init_f(ulong dummy)
{
	struct udevice *dev;
	int ret = 0;

	/*
	 * Debug UART can be used from here if required:
	 *
	 * printch('a');
	 * printhex8(0x1234);
	 * printascii("string");
	 */
	if (CONFIG_IS_ENABLED(BANNER_PRINT))
		printascii("\nU-Boot " PHASE_NAME " " PLAIN_VERSION
			   " (" U_BOOT_DATE " - " U_BOOT_TIME ")\n");

	if (IS_ENABLED(CONFIG_TPL_BUILD)) {
		for (int i = 0; i < 8; i++) {
			printdec(i);
			printascii(": ");
			if (IS_ENABLED(CONFIG_ARM64)) {
				printhex8(debug_boot_args[i*2 + 1]);
				printascii(" ");
				printhex8(debug_boot_args[i*2]);
			} else {
				printhex8(debug_boot_args[i]);
			}
			printascii("\n");
		}
	}

	/* Init secure timer */
	rockchip_stimer_init();

	if (CONFIG_IS_ENABLED(FRAMEWORK))
		ret = spl_early_init();
	if (ret) {
		debug("spl_early_init() failed: %d\n", ret);
		hang();
	}

	/* Init gd->arch.timer_rate_hz on ARMv7 */
	if (!IS_ENABLED(CONFIG_ARM64) && IS_ENABLED(CONFIG_SYS_ARCH_TIMER))
		timer_init();

	tpl_board_init();

	if (CONFIG_IS_ENABLED(DM))
		ret = uclass_get_device(UCLASS_RAM, 0, &dev);
	else
		ret = sdram_init();
	if (ret) {
		if (!CONFIG_IS_ENABLED(SILENT_CONSOLE))
			puts("DRAM init failed\n");
		hang();
	}

	if (!CONFIG_IS_ENABLED(FRAMEWORK))
		back_to_bootrom(BROM_BOOT_NEXTSTAGE);
}

int board_return_to_bootrom(struct spl_image_info *spl_image,
			    struct spl_boot_device *bootdev)
{
	int ret;

	bootstage_mark_name(BOOTSTAGE_ID_END_TPL, "end tpl");
	ret = bootstage_stash_default();
	if (ret)
		debug("Failed to stash bootstage: err=%d\n", ret);

	back_to_bootrom(BROM_BOOT_NEXTSTAGE);

	return 0;
}

u32 spl_boot_device(void)
{
	return BOOT_DEVICE_BOOTROM;
}
