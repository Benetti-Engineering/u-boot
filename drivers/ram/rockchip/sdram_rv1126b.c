// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright Contributors to the U-Boot project.

#include <dm.h>
#include <ram.h>
#include <asm/arch-rockchip/sdram.h>

#define PMUGRF_BASE			0x20130000
#define OS_REG2_REG			0x208

static int rv1126b_dmc_get_info(struct udevice *dev, struct ram_info *info)
{
	info->base = CFG_SYS_SDRAM_BASE;
	info->size = rockchip_sdram_size(PMUGRF_BASE + OS_REG2_REG);

	return 0;
}

static struct ram_ops rv1126b_dmc_ops = {
	.get_info = rv1126b_dmc_get_info,
};

static const struct udevice_id rv1126b_dmc_ids[] = {
	{ .compatible = "rockchip,rv1126b-dmc" },
	{ }
};

U_BOOT_DRIVER(rockchip_rv1126b_dmc) = {
	.name = "rockchip_rv1126b_dmc",
	.id = UCLASS_RAM,
	.of_match = rv1126b_dmc_ids,
	.ops = &rv1126b_dmc_ops,
};
