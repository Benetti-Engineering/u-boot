// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * D-Robotics X5 SoC support
 */

#include <init.h>
#include <stdio.h>
#include <asm/armv8/mmu.h>
#include <asm/global_data.h>
#include <asm/io.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/errno.h>
#include <linux/sizes.h>

DECLARE_GLOBAL_DATA_PTR;

/* Set by the DDR initialization code */
#define X5_DDR_INFO		0x31021008
#define X5_DDR_INFO_ECC		BIT(10)
#define X5_DDR_INFO_SIZE	GENMASK(7, 4)

/* The first 64MB of the DRAM belong to the secure firmware */
#define X5_DDR_BASE		0x80000000ULL
#define X5_BANK0_BASE		0x84000000ULL
#define X5_BANK1_BASE		0x100000000ULL
#define X5_BANK0_MAX_SIZE	(X5_BANK1_BASE - X5_BANK0_BASE)

static struct mm_region x5_mem_map[] = {
	{
		/* Peripherals */
		.virt = 0x0UL,
		.phys = 0x0UL,
		.size = 0x80000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		/* The sizes of the DRAM banks are set by dram_init() */
		.virt = X5_BANK0_BASE,
		.phys = X5_BANK0_BASE,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_INNER_SHARE
	}, {
		.virt = X5_BANK1_BASE,
		.phys = X5_BANK1_BASE,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) | PTE_BLOCK_INNER_SHARE
	}, {
		/* List terminator */
		0,
	}
};

struct mm_region *mem_map = x5_mem_map;

int print_cpuinfo(void)
{
	printf("SoC:   D-Robotics X5\n");

	return 0;
}

int board_init(void)
{
	return 0;
}

static phys_size_t x5_dram_size(void)
{
	u32 info = readl(X5_DDR_INFO);
	phys_size_t size;

	switch (FIELD_GET(X5_DDR_INFO_SIZE, info)) {
	case 0:
		size = SZ_1G;
		break;
	case 1:
		size = SZ_2G;
		break;
	case 2:
		size = SZ_4G;
		break;
	case 3:
		size = SZ_8G;
		break;
	case 4:
		size = 6ULL * SZ_1G;
		break;
	default:
		return 0;
	}

	/* The ECC data takes one eighth of the memory */
	if (info & X5_DDR_INFO_ECC)
		size -= size / 8;

	return size;
}

int dram_init(void)
{
	phys_size_t size = x5_dram_size();

	if (!size)
		return -EINVAL;

	gd->ram_base = X5_BANK0_BASE;
	gd->ram_size = size - (X5_BANK0_BASE - X5_DDR_BASE);

	x5_mem_map[1].size = min_t(phys_size_t, gd->ram_size, X5_BANK0_MAX_SIZE);
	x5_mem_map[2].size = gd->ram_size - x5_mem_map[1].size;

	return 0;
}

int dram_init_banksize(void)
{
	gd->dram[0].start = X5_BANK0_BASE;
	gd->dram[0].size = min_t(phys_size_t, gd->ram_size, X5_BANK0_MAX_SIZE);
	gd->dram[1].start = X5_BANK1_BASE;
	gd->dram[1].size = gd->ram_size - gd->dram[0].size;

	return 0;
}

/* Most DMA masters are used with 32-bit addresses */
phys_addr_t board_get_usable_ram_top(phys_size_t total_size)
{
	return X5_BANK0_BASE + min_t(phys_size_t, gd->ram_size, X5_BANK0_MAX_SIZE);
}
