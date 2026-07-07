// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: Copyright contributors to the U-Boot project.

#define LOG_CATEGORY LOGC_ARCH

#include <dm.h>
#include <misc.h>
#include <asm/armv8/mmu.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/io.h>
#include <linux/hw_bitfield.h>

#define PMUIO0_IOC_BASE			0xfd1b0000
#define GPIO0B_IOMUX_SEL_1		0x000c
#define GPIO0B7_SEL_MASK		GENMASK(15, 12)
#define GPIO0C_IOMUX_SEL_0		0x0010
#define GPIO0C0_SEL_MASK		GENMASK(3, 0)
#define GPIO0B_PULL			0x0304
#define GPIO0B7_PULL_MASK		GENMASK(15, 14)
#define GPIO0C_PULL			0x0308
#define GPIO0C0_PULL_MASK		GENMASK(1, 0)

#define PMU_SGRF_BASE			0xfd330000
#define PMU_SGRF_SOC_CON0		0x0000

#define SGRF_FW_DDR_BASE		0xfd740000
#define FW_DDR_MST_EMMC_RD_DIS_L	0x02c8
#define FW_DDR_MST_EMMC_WR_DIS_L	0x02d0
#define FW_DDR_MST_SDMMC0_DIS_L		0x02d8
#define FW_DDR_MST_FSPI_DIS_L		0x02e0
#define FW_DDR_MST_NANDC_DIS_L		0x02e8

#define SGRF_FW_SYSMEM_BASE		0xfdfb0000
#define FW_SYSMEM_MST0			0x0030
#define FW_SYSMEM_MST1			0x0034
#define FW_SYSMEM_MST2			0x0038
#define FW_SYSMEM_MST3			0x003c

const char * const boot_devices[BROM_LAST_BOOTSOURCE + 1] = {
	[BROM_BOOTSOURCE_EMMC] = "/soc/mmc@fde10000",
	[BROM_BOOTSOURCE_SPINOR] = "/soc/spi@fde20000/flash@0",
	[BROM_BOOTSOURCE_SD] = "/soc/mmc@fde00000",
};

static struct mm_region rk3538_mem_map[] = {
	{
		.virt = 0x0UL,
		.phys = 0x0UL,
		.size = 0xf0000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		.virt = 0xf0000000UL,
		.phys = 0xf0000000UL,
		.size = 0x10000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		/* List terminator */
		0,
	}
};

struct mm_region *mem_map = rk3538_mem_map;

void board_debug_uart_init(void)
{
	if (!IS_ENABLED(CONFIG_TPL_BUILD))
		return;

	/* gpio0b7_sel=uart0_rx_m0 */
	writel(FIELD_PREP_WM16(GPIO0B7_SEL_MASK, 1),
	       PMUIO0_IOC_BASE + GPIO0B_IOMUX_SEL_1);
	/* gpio0c0_sel=uart0_tx_m0 */
	writel(FIELD_PREP_WM16(GPIO0C0_SEL_MASK, 1),
	       PMUIO0_IOC_BASE + GPIO0C_IOMUX_SEL_0);
	/* gpio0b7_pull=up */
	writel(FIELD_PREP_WM16(GPIO0B7_PULL_MASK, 1),
	       PMUIO0_IOC_BASE + GPIO0B_PULL);
	/* gpio0c0_pull=up */
	writel(FIELD_PREP_WM16(GPIO0C0_PULL_MASK, 1),
	       PMUIO0_IOC_BASE + GPIO0C_PULL);
}

int arch_cpu_init(void)
{
	if (!IS_ENABLED(CONFIG_SPL_BUILD))
		return 0;

	/* dbg_core_en and dbg_m_en */
	writel(0x000c000c, PMU_SGRF_BASE + PMU_SGRF_SOC_CON0);

	/* set emmc access sys_mem */
	writel(FIELD_PREP_WM16(GENMASK(11, 8), 0),
	       SGRF_FW_SYSMEM_BASE + FW_SYSMEM_MST2);
	/* set emmc access DDR region0 */
	writel(FIELD_PREP_WM16(BIT(0), 0),
	       SGRF_FW_DDR_BASE + FW_DDR_MST_EMMC_RD_DIS_L);
	writel(FIELD_PREP_WM16(BIT(0), 0),
	       SGRF_FW_DDR_BASE + FW_DDR_MST_EMMC_WR_DIS_L);

	/* set sdmmc0 access sys_mem */
	writel(FIELD_PREP_WM16(GENMASK(13, 12), 0),
	       SGRF_FW_SYSMEM_BASE + FW_SYSMEM_MST2);
	/* set sdmmc0 access DDR region0 */
	writel(FIELD_PREP_WM16(BIT(0), 0),
	       SGRF_FW_DDR_BASE + FW_DDR_MST_SDMMC0_DIS_L);

	/* set fspi access sys_mem */
	writel(FIELD_PREP_WM16(GENMASK(15, 14), 0),
	       SGRF_FW_SYSMEM_BASE + FW_SYSMEM_MST2);
	/* set fspi access DDR region0 */
	writel(FIELD_PREP_WM16(BIT(0), 0),
	       SGRF_FW_DDR_BASE + FW_DDR_MST_FSPI_DIS_L);

	return 0;
}

#define HP_TIMER_BASE			CONFIG_ROCKCHIP_STIMER_BASE
#define HP_CTRL_REG			0x04
#define TIMER_EN			BIT(0)
#define HP_LOAD_COUNT0_REG		0x14
#define HP_LOAD_COUNT1_REG		0x18

void rockchip_stimer_init(void)
{
	u32 reg;

	if (!IS_ENABLED(CONFIG_XPL_BUILD))
		return;

	reg = readl(HP_TIMER_BASE + HP_CTRL_REG);
	if (FIELD_GET(TIMER_EN, reg))
		return;

	writel(0xffffffff, HP_TIMER_BASE + HP_LOAD_COUNT0_REG);
	writel(0xffffffff, HP_TIMER_BASE + HP_LOAD_COUNT1_REG);
	writel(FIELD_PREP_WM16(TIMER_EN, 1), HP_TIMER_BASE + HP_CTRL_REG);
}

#define RK3538_OTP_CPU_CODE_OFFSET		0x02

int checkboard(void)
{
	struct udevice *dev;
	u8 cpu_code[2];
	int ret;

	if (!IS_ENABLED(CONFIG_ROCKCHIP_OTP) || !CONFIG_IS_ENABLED(MISC))
		return 0;

	ret = uclass_get_device_by_driver(UCLASS_MISC,
					  DM_DRIVER_GET(rockchip_otp), &dev);
	if (ret) {
		log_debug("Could not find otp device, ret=%d\n", ret);
		return 0;
	}

	/* cpu-code: SoC model, e.g. 0x35 0x38 or 0x35 0x39 */
	ret = misc_read(dev, RK3538_OTP_CPU_CODE_OFFSET, cpu_code, 2);
	if (ret < 0) {
		log_debug("Could not read cpu-code, ret=%d\n", ret);
		return 0;
	}

	printf("SoC:   RK%02x%02x\n", cpu_code[0], cpu_code[1]);

	return 0;
}
