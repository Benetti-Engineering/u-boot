// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: Copyright contributors to the U-Boot project.

#define LOG_CATEGORY LOGC_ARCH

#include <dm.h>
#include <misc.h>
#include <asm/armv8/mmu.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/cru_rv1126b.h>
#include <asm/io.h>
#include <linux/hw_bitfield.h>

#define PERI_GRF_BASE			0x20110000
#define USB3DRD_CON1			0x003c

#define GPIO0_IOC_BASE			0x201a0000
#define GPIO0B_IOMUX_SEL_0_REG		0x0008
#define GPIO0B3_SEL_MASK		GENMASK(15, 12)
#define GPIO0B_IOMUX_SEL_1_REG		0x000c
#define GPIO0B4_SEL_MASK		GENMASK(3, 0)
#define GPIO0B_PULL_REG			0x0200
#define GPIO0B4_PULL_MASK		GENMASK(9, 8)
#define GPIO0B3_PULL_MASK		GENMASK(7, 6)

#define SYS_SGRF_BASE			0x20220000
#define AHB_SECURE_SGRF_CON		0x0014
#define AXI_SECURE_SGRF_CON0		0x0018
#define OTP_SGRF_CON			0x001c
#define FIREWALL_SLV_CON0		0x0020
#define FIREWALL_SLV_CON1		0x0024
#define FIREWALL_SLV_CON2		0x0028
#define FIREWALL_SLV_CON3		0x002c
#define FIREWALL_SLV_CON4		0x0030
#define FIREWALL_SLV_CON5		0x0034

const char * const boot_devices[BROM_LAST_BOOTSOURCE + 1] = {
	[BROM_BOOTSOURCE_EMMC] = "/soc/mmc@21470000",
	[BROM_BOOTSOURCE_SPINOR] = "/soc/spi@21460000/flash@0",
	[BROM_BOOTSOURCE_SD] = "/soc/mmc@21d60000",
};

static struct mm_region rv1126b_mem_map[] = {
	{
		.virt = 0x0UL,
		.phys = 0x0UL,
		.size = 0x20000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		.virt = 0x20000000UL,
		.phys = 0x20000000UL,
		.size = 0x10000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		.virt = 0x30000000UL,
		.phys = 0x30000000UL,
		.size = 0xff1e000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		.virt = 0x3ff1e000UL,
		.phys = 0x3ff1e000UL,
		.size = 0xe2000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		.virt = 0x40000000UL,
		.phys = 0x40000000UL,
		.size = 0xc0000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		/* List terminator */
		0,
	}
};

struct mm_region *mem_map = rv1126b_mem_map;

void board_debug_uart_init(void)
{
	if (!IS_ENABLED(CONFIG_TPL_BUILD))
		return;

	/* sclk_uart0_sel=osc */
	writel(FIELD_PREP_WM16(SCLK_UART0_SEL_MASK, SCLK_UART0_SEL_24M),
	       RV1126B_PMU_CLKSEL_CON(3));
	/* sclk_uart0_src_sel=osc sclk_uart0_src_div=0 */
	writel(FIELD_PREP_WM16(SCLK_UART0_SRC_SEL_MASK, SCLK_UART_SEL_24M) |
	       FIELD_PREP_WM16(SCLK_UART0_SRC_DIV_MASK, 0),
	       RV1126B_CLKSEL_CON(12));
	/* gpio0b3_sel=uart0_tx_m2 */
	writel(FIELD_PREP_WM16(GPIO0B3_SEL_MASK, 1),
	       GPIO0_IOC_BASE + GPIO0B_IOMUX_SEL_0_REG);
	/* gpio0b4_sel=uart0_rx_m2 */
	writel(FIELD_PREP_WM16(GPIO0B4_SEL_MASK, 1),
	       GPIO0_IOC_BASE + GPIO0B_IOMUX_SEL_1_REG);
	/* gpio0b4_pull=up gpio0b3_pull=up */
	writel(FIELD_PREP_WM16(GPIO0B4_PULL_MASK, 1) |
	       FIELD_PREP_WM16(GPIO0B3_PULL_MASK, 1),
	       GPIO0_IOC_BASE + GPIO0B_PULL_REG);
}

int arch_cpu_init(void)
{
	if (!IS_ENABLED(CONFIG_SPL_BUILD))
		return 0;

	/* Set emmc master secure */
	writel(0x00010000, SYS_SGRF_BASE + AHB_SECURE_SGRF_CON);
	/* Set fspi master secure */
	writel(0x00020000, SYS_SGRF_BASE + AHB_SECURE_SGRF_CON);
	/* Set sdmmc0 master secure */
	writel(0x00040000, SYS_SGRF_BASE + AHB_SECURE_SGRF_CON);
	/* Set sdmmc1 master secure */
	writel(0x00080000, SYS_SGRF_BASE + AHB_SECURE_SGRF_CON);
	/* Set rkce master secure */
	writel(0x80038000, SYS_SGRF_BASE + AXI_SECURE_SGRF_CON0);
	/* Set decom master secure */
	writel(0x00c00000, SYS_SGRF_BASE + AXI_SECURE_SGRF_CON0);

	/* Set all devices slave non-secure */
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_SLV_CON0);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_SLV_CON1);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_SLV_CON2);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_SLV_CON3);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_SLV_CON4);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_SLV_CON5);

	/* Set OTP to non-secure mode */
	writel(0x00020000, SYS_SGRF_BASE + OTP_SGRF_CON);

	/* Disable USB3DRD U3 port, later enabled in COMBPHY driver */
	writel(0xffff0189, PERI_GRF_BASE + USB3DRD_CON1);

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

#define RK1126B_OTP_CPU_CODE_OFFSET		0x02

int checkboard(void)
{
	u8 cpu_code[2];
	struct udevice *dev;
	int ret;

	if (!IS_ENABLED(CONFIG_ROCKCHIP_OTP) || !CONFIG_IS_ENABLED(MISC))
		return 0;

	ret = uclass_get_device_by_driver(UCLASS_MISC,
					  DM_DRIVER_GET(rockchip_otp), &dev);
	if (ret) {
		log_debug("Could not find otp device, ret=%d\n", ret);
		return 0;
	}

	/* cpu-code: SoC model, e.g. 0x11 0x26 */
	ret = misc_read(dev, RK1126B_OTP_CPU_CODE_OFFSET, cpu_code, 2);
	if (ret < 0) {
		log_debug("Could not read cpu-code, ret=%d\n", ret);
		return 0;
	}

	printf("SoC:   RV%02x%02xB\n", cpu_code[0], cpu_code[1]);

	return 0;
}
