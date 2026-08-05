// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: Copyright contributors to the U-Boot project.

#include <dm.h>
#include <ram.h>
#include <asm/arch-rockchip/sdram.h>

#define PMU_GRF_BASE			0x20130000
#define OS_REG2_REG			0x0208

#if IS_ENABLED(CONFIG_TPL_BUILD) && !CONFIG_IS_ENABLED(DM)

int sdram_init(void)
{
	return -ENOSYS;
}

#else

static int rv1126b_dmc_get_info(struct udevice *dev, struct ram_info *info)
{
	info->size = rockchip_sdram_size(PMU_GRF_BASE + OS_REG2_REG);

	if (info->size == SZ_4G)
		info->base = 0;
	else
		info->base = CFG_SYS_SDRAM_BASE;

	return 0;
}

static const struct ram_ops rv1126b_dmc_ops = {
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

#endif
