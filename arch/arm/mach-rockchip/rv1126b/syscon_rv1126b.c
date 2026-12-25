// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright Contributors to the U-Boot project.

#include <dm.h>
#include <asm/arch-rockchip/clock.h>

static const struct udevice_id rv1126b_syscon_ids[] = {
	{ .compatible = "rockchip,rv1126b-grf", .data = ROCKCHIP_SYSCON_GRF },
	{ }
};

U_BOOT_DRIVER(rockchip_rv1126b_syscon) = {
	.name = "rockchip_rv1126b_syscon",
	.id = UCLASS_SYSCON,
	.of_match = rv1126b_syscon_ids,
#if CONFIG_IS_ENABLED(OF_REAL)
	.bind = dm_scan_fdt_dev,
#endif
};
