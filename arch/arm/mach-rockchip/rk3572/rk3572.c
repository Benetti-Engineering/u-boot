// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: Copyright contributors to the U-Boot project.

#define LOG_CATEGORY LOGC_ARCH

#include <dm.h>
#include <misc.h>
#include <asm/armv8/mmu.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/cru_rk3572.h>
#include <asm/io.h>
#include <linux/hw_bitfield.h>

#define SYS_SGRF_BASE				0x26008000
#define SYS_SGRF_SOC_CON8			0x0040

#define SGRF_FW_BASE				0x2600a000
#define SGRF_MST_DOMAIN_CON0			0x0000
#define SGRF_MST_DOMAIN_CON1			0x0004
#define SGRF_MST_DOMAIN_CON2			0x0008
#define SGRF_MST_DOMAIN_CON3			0x000c
#define SGRF_MST_DOMAIN_CON4			0x0010
#define SGRF_MST_DOMAIN_CON5			0x0014
#define SGRF_MST_DOMAIN_CON6			0x0018
#define SGRF_MST_DOMAIN_CON7			0x001c
#define SGRF_MST_DOMAIN_CON8			0x0020
#define SGRF_MST_DOMAIN_CON9			0x0024
#define SGRF_MST_DOMAIN_CON10			0x0028

#define SYS_GRF_BASE				0x26010000
#define SYS_GRF_SOC_CON03			0x000c
#define SYS_GRF_SOC_CON10			0x0028

#define BIGCORE_GRF_BASE			0x26012000
#define BIGCORE_GRF_CPU_CON1			0x0038
#define BIGCORE_GRF_CPU_MEM_CFG_HDSPRF		0x0040
#define BIGCORE_GRF_CPU_MEM_CFG_HSSPRF_LOW	0x0044

#define LITCORE0_GRF_BASE			0x26014000
#define LITCORE0_GRF_CPU_CON1			0x0038
#define LITCORE0_GRF_CPU_MEM_CFG_HDSPRF		0x0040
#define LITCORE0_GRF_CPU_MEM_CFG_HSSPRF_LOW	0x0044

#define LITCORE1_GRF_BASE			0x26016000
#define LITCORE1_GRF_CPU_CON1			0x0038
#define LITCORE1_GRF_CPU_MEM_CFG_HDSPRF		0x0040
#define LITCORE1_GRF_CPU_MEM_CFG_HSSPRF_LOW	0x0044

#define CCI_GRF_BASE				0x26018000
#define CCI_GRF_CCI_CON0			0x0000
#define CCI_GRF_CCI_CON1			0x0004
#define CCI_GRF_CCI_MEM_CFG_HDSPRF		0x0054

#define PHP_GRF_BASE				0x26026000
#define USB3OTG0_CON1				0x0014
#define USB3OTG1_CON1				0x0034

#define PMU1_GRF_BASE				0x26042000
#define PMU1_GRF_SOC_CON0			0x0000

#define PMUIO1_IOC_BASE				0x26074000
#define GPIO0D_IOMUX_SEL_1			0x001c
#define GPIO0D5_SEL_MASK			GENMASK(7, 4)
#define GPIO0D4_SEL_MASK			GENMASK(3, 0)
#define GPIO0D_PULL				0x020c
#define GPIO0D5_PULL_MASK			GENMASK(11, 10)
#define GPIO0D4_PULL_MASK			GENMASK(9, 8)

const char * const boot_devices[BROM_LAST_BOOTSOURCE + 1] = {
	[BROM_BOOTSOURCE_EMMC] = "/soc/mmc@2a010000",
	[BROM_BOOTSOURCE_SPINOR] = "/soc/spi@2a020000/flash@0",
	[BROM_BOOTSOURCE_SD] = "/soc/mmc@2a090000",
	[BROM_BOOTSOURCE_UFS] = "/soc/ufshc@29e00000",
};

static struct mm_region rk3572_mem_map[] = {
	{
		.virt = 0x20000000UL,
		.phys = 0x20000000UL,
		.size = 0x20000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		.virt = 0x40000000UL,
		.phys = 0x40000000UL,
		.size = 0x800000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		.virt = 0xc00000000UL,
		.phys = 0xc00000000UL,
		.size = 0x400000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		/* List terminator */
		0,
	}
};

struct mm_region *mem_map = rk3572_mem_map;

void board_debug_uart_init(void)
{
	if (!IS_ENABLED(CONFIG_TPL_BUILD))
		return;

	/* sclk_uart0_sel=osc sclk_uart0_div=0 */
	writel(FIELD_PREP_WM16(CLK_UART_SEL_MASK, CLK_UART_SEL_24M) |
	       FIELD_PREP_WM16(CLK_UART_DIV_MASK, 0),
	       RK3572_CLKSEL_CON(71));
	/* gpio0d5_sel=uart0_rx_m0 gpio0d4_sel=uart0_tx_m0 */
	writel(FIELD_PREP_WM16(GPIO0D5_SEL_MASK, 9) |
	       FIELD_PREP_WM16(GPIO0D4_SEL_MASK, 9),
	       PMUIO1_IOC_BASE + GPIO0D_IOMUX_SEL_1);
	/* gpio0d5_pull=up gpio0d4_pull=up */
	writel(FIELD_PREP_WM16(GPIO0D5_PULL_MASK, 3) |
	       FIELD_PREP_WM16(GPIO0D4_PULL_MASK, 3),
	       PMUIO1_IOC_BASE + GPIO0D_PULL);
}

int arch_cpu_init(void)
{
	u32 val;

	if (!IS_ENABLED(CONFIG_SPL_BUILD))
		return 0;

	/* Set emmc master domain */
	val = readl(SGRF_FW_BASE + SGRF_MST_DOMAIN_CON3);
	writel(val | (0x7 << 4) | 0x7, SGRF_FW_BASE + SGRF_MST_DOMAIN_CON3);
	/* Set sdmmc master domain */
	val = readl(SGRF_FW_BASE + SGRF_MST_DOMAIN_CON2);
	writel(val | (0x7 << 16), SGRF_FW_BASE + SGRF_MST_DOMAIN_CON2);
	/* Set usb3otg0 master domain */
	val = readl(SGRF_FW_BASE + SGRF_MST_DOMAIN_CON1);
	writel(val | (0x7 << 20) | (0x7 << 16), SGRF_FW_BASE + SGRF_MST_DOMAIN_CON1);
	/* Set usb3otg0 master domain */
	val = readl(SGRF_FW_BASE + SGRF_MST_DOMAIN_CON1);
	writel(val | (0x7 << 4) | 0x7, SGRF_FW_BASE + SGRF_MST_DOMAIN_CON1);
	/* Set fspi0 and fspi1 master domain */
	val = readl(SGRF_FW_BASE + SGRF_MST_DOMAIN_CON2);
	writel(val | (0x7 << 24) | (0x7 << 28), SGRF_FW_BASE + SGRF_MST_DOMAIN_CON2);

	/*
	 * Enable cci channels for below module AXI R/W
	 * Module: GMAC, PCIe, SATA, USB3
	 */
	writel(0xffffffff, SYS_SGRF_BASE + SYS_SGRF_SOC_CON8);

	/*
	 * Only enable PCIe NOC timeout, Other IP likes NVM, DSMC
	 * and USB have their own timeout design internally. Two
	 * timeout mechanisms would conflict each other.
	 */
	writel(0x03c003c0, SYS_GRF_BASE + SYS_GRF_SOC_CON10);

	/*
	 * bit0: Force rdata all 1's when pcie slv err occur
	 * bit1: Force rresp 2'b0 when pcie slv err occur
	 * We forces rdata to all 1's but doesn't force rresp
	 * to 0(normal response) to CPU, so NOC timeout can capture
	 * it and print a log in the irq for debugging purpose.
	 */
	writel(0x00010001, CCI_GRF_BASE + CCI_GRF_CCI_CON1);

	/*
	 * The default read margin (RM) value is 4, and the CPU startup
	 * voltage is 850mV. Set RM value to 2 provides the optimal read
	 * margin for this voltage level.
	 */
	/* Set litcore0 RM to 2 */
	writel(0x00010001, LITCORE0_GRF_BASE + LITCORE0_GRF_CPU_CON1);
	writel(0x001c0008, LITCORE0_GRF_BASE + LITCORE0_GRF_CPU_MEM_CFG_HDSPRF);
	writel(0x001c0008, LITCORE0_GRF_BASE + LITCORE0_GRF_CPU_MEM_CFG_HSSPRF_LOW);
	/* Set litcore1 RM to 2 */
	writel(0x00010001, LITCORE1_GRF_BASE + LITCORE1_GRF_CPU_CON1);
	writel(0x001c0008, LITCORE1_GRF_BASE + LITCORE1_GRF_CPU_MEM_CFG_HDSPRF);
	writel(0x001c0008, LITCORE1_GRF_BASE + LITCORE1_GRF_CPU_MEM_CFG_HSSPRF_LOW);
	/* Set cci RM to 2 */
	writel(0x40004000, CCI_GRF_BASE + CCI_GRF_CCI_CON0);
	writel(0x001c0008, CCI_GRF_BASE + CCI_GRF_CCI_MEM_CFG_HDSPRF);
	/* Set bigcore RM to 2 */
	writel(0x00010001, BIGCORE_GRF_BASE + BIGCORE_GRF_CPU_CON1);
	writel(0x001c0008, BIGCORE_GRF_BASE + BIGCORE_GRF_CPU_MEM_CFG_HDSPRF);
	writel(0x001c0008, BIGCORE_GRF_BASE + BIGCORE_GRF_CPU_MEM_CFG_HSSPRF_LOW);

	/* Disable USB3OTG U3 ports, later enabled in COMBPHY driver */
	writel(0xffff0189, PHP_GRF_BASE + USB3OTG0_CON1);
	writel(0xffff0189, PHP_GRF_BASE + USB3OTG1_CON1);

	/* Set UART1 uartx_dma_rx_single_bypass 1 */
	writel(0x20002000, PMU1_GRF_BASE + PMU1_GRF_SOC_CON0);
	/* Set UART0-UART11 uartx_dma_rx_single_bypass 1 */
	writel(0x0fff0ffd, SYS_GRF_BASE + SYS_GRF_SOC_CON03);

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

#define RK3572_OTP_CPU_CODE_OFFSET		0x02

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

	/* cpu-code: SoC model, e.g. 0x35 0x72 */
	ret = misc_read(dev, RK3572_OTP_CPU_CODE_OFFSET, cpu_code, 2);
	if (ret < 0) {
		log_debug("Could not read cpu-code, ret=%d\n", ret);
		return 0;
	}

	printf("SoC:   RK%02x%02x\n", cpu_code[0], cpu_code[1]);

	return 0;
}
