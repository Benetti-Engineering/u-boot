// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: Copyright contributors to the U-Boot project.

#define LOG_CATEGORY LOGC_ARCH

#include <dm.h>
#include <misc.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/cru_rv1103b.h>
#include <asm/io.h>
#include <linux/hw_bitfield.h>

#define PMUIO0_IOC_BASE			0x201b0000
#define GPIO0A_IOMUX_SEL_1_REG		0x0004
#define GPIO0A6_SEL_MASK		GENMASK(11, 8)
#define GPIO0A5_SEL_MASK		GENMASK(7, 4)
#define GPIO0A_PULL_REG			0x0200
#define GPIO0A6_PULL_MASK		GENMASK(13, 12)
#define GPIO0A5_PULL_MASK		GENMASK(11, 10)

#define SYS_SGRF_BASE			0x20250000
#define FIREWALL_CON0			0x0020
#define FIREWALL_CON1			0x0024
#define FIREWALL_CON2			0x0028
#define FIREWALL_CON3			0x002c
#define FIREWALL_CON4			0x0030
#define FIREWALL_CON5			0x0034
#define FIREWALL_CON7			0x003c

const char * const boot_devices[BROM_LAST_BOOTSOURCE + 1] = {
	[BROM_BOOTSOURCE_EMMC] = "/soc/mmc@20d30000",
	[BROM_BOOTSOURCE_SPINOR] = "/soc/spi@20d40000/flash@0",
	[BROM_BOOTSOURCE_SD] = "/soc/mmc@20d20000",
};

void board_debug_uart_init(void)
{
	if (!IS_ENABLED(CONFIG_TPL_BUILD))
		return;

	/* sclk_uart0_src_sel=osc */
	writel(FIELD_PREP_WM16(CLK_UART0_SEL_MASK, CLK_UART_SEL_24M),
	       RV1103B_CLKSEL_CON(32));
	/* gpio0a6_sel=uart0_rx_m0 gpio0a5_sel=uart0_tx_m0 */
	writel(FIELD_PREP_WM16(GPIO0A6_SEL_MASK, 1) |
	       FIELD_PREP_WM16(GPIO0A5_SEL_MASK, 1),
	       PMUIO0_IOC_BASE + GPIO0A_IOMUX_SEL_1_REG);
	/* gpio0a6_pull=up gpio0a5_pull=up */
	writel(FIELD_PREP_WM16(GPIO0A6_PULL_MASK, 1) |
	       FIELD_PREP_WM16(GPIO0A5_PULL_MASK, 1),
	       PMUIO0_IOC_BASE + GPIO0A_PULL_REG);
}

int arch_cpu_init(void)
{
	if (!IS_ENABLED(CONFIG_SPL_BUILD))
		return 0;

	/* Select non-secure OTPC */
	writel(FIELD_PREP_WM16(BIT(1), 0), SYS_SGRF_BASE + 0x0018);

	/* Set all devices to non-secure */
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_CON0);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_CON1);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_CON2);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_CON3);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_CON4);
	writel(0xffff0000, SYS_SGRF_BASE + FIREWALL_CON5);
	writel(0x01f00000, SYS_SGRF_BASE + FIREWALL_CON7);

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

	asm volatile("mcr p15, 0, %0, c14, c0, 0" : : "r" (CONFIG_COUNTER_FREQUENCY));
	writel(0xffffffff, HP_TIMER_BASE + HP_LOAD_COUNT0_REG);
	writel(0xffffffff, HP_TIMER_BASE + HP_LOAD_COUNT1_REG);
	writel(FIELD_PREP_WM16(TIMER_EN, 1), HP_TIMER_BASE + HP_CTRL_REG);
}

#define RV1103B_OTP_CPU_CODE_OFFSET		0x02
#define RV1103B_OTP_VARIANT_OFFSET		0x2a

int checkboard(void)
{
	u8 cpu_code[2], specification, package, variant[2];
	struct udevice *dev;
	char suffix[3];
	int ret;

	if (!IS_ENABLED(CONFIG_ROCKCHIP_OTP) || !CONFIG_IS_ENABLED(MISC))
		return 0;

	ret = uclass_get_device_by_driver(UCLASS_MISC,
					  DM_DRIVER_GET(rockchip_otp), &dev);
	if (ret) {
		log_debug("Could not find otp device, ret=%d\n", ret);
		return 0;
	}

	/* cpu-code: SoC model, e.g. 0x11 0x03 or 0x11 0x06 */
	ret = misc_read(dev, RV1103B_OTP_CPU_CODE_OFFSET, cpu_code, 2);
	if (ret < 0) {
		log_debug("Could not read cpu-code, ret=%d\n", ret);
		return 0;
	}

	/* variant: used to identify RV110xBG SoC variant */
	ret = misc_read(dev, RV1103B_OTP_VARIANT_OFFSET, variant, 2);
	if (ret < 0) {
		log_debug("Could not read variant, ret=%d\n", ret);
		return 0;
	}
	if (variant[0] & 0x1f) {
		specification = variant[0] & 0x1f;
		/* package: likely SoC variant revision, 0x2 for RV1106BG3 */
		package = variant[1] & 0x7;
	} else {
		specification = 0;
		package = 0;
	}

	/* for RV1106BG3 i.e. '@' + 0x7 = 'G' */
	suffix[0] = specification > 1 ? '@' + specification : '\0';
	/* for RV1106BG3 i.e. '0' + 0x3 = '3' */
	suffix[1] = package > 0 ? '0' + package : '\0';
	suffix[2] = '\0';

	printf("SoC:   RV%02x%02xB%s\n", cpu_code[0], cpu_code[1], suffix);

	return 0;
}
