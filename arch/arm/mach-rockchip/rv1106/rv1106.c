// SPDX-License-Identifier: GPL-2.0-or-later
// SPDX-FileCopyrightText: Copyright contributors to the U-Boot project.

#define LOG_CATEGORY LOGC_ARCH

#include <dm.h>
#include <misc.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/cru_rv1106.h>
#include <asm/io.h>
#include <linux/hw_bitfield.h>

#define PERI_SGRF_BASE			0xff070000
#define PERI_SGRF_FIREWALL_CON0		0x0020
#define PERI_SGRF_FIREWALL_CON1		0x0024
#define PERI_SGRF_FIREWALL_CON2		0x0028
#define PERI_SGRF_FIREWALL_CON3		0x002c
#define PERI_SGRF_FIREWALL_CON4		0x0030
#define PERI_SGRF_SOC_CON3		0x00bc

#define CORE_SGRF_BASE			0xff076000
#define CORE_SGRF_FIREWALL_CON0		0x0020
#define CORE_SGRF_FIREWALL_CON1		0x0024
#define CORE_SGRF_FIREWALL_CON2		0x0028
#define CORE_SGRF_FIREWALL_CON3		0x002c
#define CORE_SGRF_FIREWALL_CON4		0x0030
#define CORE_SGRF_CPU_CTRL_CON		0x0040

#define PMU_SGRF_BASE			0xff080000

#define GPIO1_IOC_BASE			0xff538000
#define GPIO1B_IOMUX_SEL_L_REG		0x0008
#define GPIO1B3_SEL_MASK		GENMASK(14, 12)
#define GPIO1B2_SEL_MASK		GENMASK(10, 8)
#define GPIO1B_PULL_REG			0x01c4
#define GPIO1B3_PULL_MASK		GENMASK(7, 6)
#define GPIO1B2_PULL_MASK		GENMASK(5, 4)

#define FW_DDR_BASE			0xff900000
#define FW_DDR_MST3_REG			0x004c

#define FW_SHRM_BASE			0xff910000
#define FW_SHRM_MST1_REG		0x0044

const char * const boot_devices[BROM_LAST_BOOTSOURCE + 1] = {
	[BROM_BOOTSOURCE_EMMC] = "/soc/mmc@ffa90000",
	[BROM_BOOTSOURCE_SPINOR] = "/soc/spi@ffac0000/flash@0",
	[BROM_BOOTSOURCE_SD] = "/soc/mmc@ffaa0000",
};

void board_debug_uart_init(void)
{
	if (!IS_ENABLED(CONFIG_TPL_BUILD))
		return;

	/* sclk_uart2_src_sel=osc */
	writel(FIELD_PREP_WM16(CLK_UART_SEL_MASK, CLK_UART_SEL_24M),
	       RV1106_CLKSEL_CON(11));
	/* gpio1b3_sel=uart2_rx_m1 gpio1b2_sel=uart2_tx_m1 */
	writel(FIELD_PREP_WM16(GPIO1B3_SEL_MASK, 2) |
	       FIELD_PREP_WM16(GPIO1B2_SEL_MASK, 2),
	       GPIO1_IOC_BASE + GPIO1B_IOMUX_SEL_L_REG);
	/* gpio1b3_pull=up gpio1b2_pull=up */
	writel(FIELD_PREP_WM16(GPIO1B3_PULL_MASK, 1) |
	       FIELD_PREP_WM16(GPIO1B2_PULL_MASK, 1),
	       GPIO1_IOC_BASE + GPIO1B_PULL_REG);
}

int arch_cpu_init(void)
{
	if (!IS_ENABLED(CONFIG_SPL_BUILD))
		return 0;

	/* Set all devices to non-secure */
	writel(0xffff0000, PERI_SGRF_BASE + PERI_SGRF_FIREWALL_CON0);
	writel(0xffff0000, PERI_SGRF_BASE + PERI_SGRF_FIREWALL_CON1);
	writel(0xffff0000, PERI_SGRF_BASE + PERI_SGRF_FIREWALL_CON2);
	writel(0xffff0000, PERI_SGRF_BASE + PERI_SGRF_FIREWALL_CON3);
	writel(0xffff0000, PERI_SGRF_BASE + PERI_SGRF_FIREWALL_CON4);
	writel(0x000f0000, PERI_SGRF_BASE + PERI_SGRF_SOC_CON3);
	writel(0xffff0000, CORE_SGRF_BASE + CORE_SGRF_FIREWALL_CON0);
	writel(0xffff0000, CORE_SGRF_BASE + CORE_SGRF_FIREWALL_CON1);
	writel(0xffff0000, CORE_SGRF_BASE + CORE_SGRF_FIREWALL_CON2);
	writel(0xffff0000, CORE_SGRF_BASE + CORE_SGRF_FIREWALL_CON3);
	writel(0xffff0000, CORE_SGRF_BASE + CORE_SGRF_FIREWALL_CON4);
	writel(0x00030002, CORE_SGRF_BASE + CORE_SGRF_CPU_CTRL_CON);
	writel(0x20000000, PMU_SGRF_BASE);

	/* Set the emmc and fspi to access secure area */
	writel(0x00000000, FW_DDR_BASE + FW_DDR_MST3_REG);
	writel(0xff00ffff, FW_SHRM_BASE + FW_SHRM_MST1_REG);

	return 0;
}

#define RV1106_OTP_CPU_CODE_OFFSET		0x02
#define RV1106_OTP_SPECIFICATION_OFFSET		0x07

int checkboard(void)
{
	u8 cpu_code[2], specification, package;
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

	/* cpu-code: SoC model, e.g. 0x11 0x06 or 0x11 0x03 */
	ret = misc_read(dev, RV1106_OTP_CPU_CODE_OFFSET, cpu_code, 2);
	if (ret < 0) {
		log_debug("Could not read cpu-code, ret=%d\n", ret);
		return 0;
	}

	/* specification: SoC variant, e.g. 0xA for RV1106G3 */
	ret = misc_read(dev, RV1106_OTP_SPECIFICATION_OFFSET, &specification, 1);
	if (ret < 0) {
		log_debug("Could not read specification, ret=%d\n", ret);
		return 0;
	}
	/* package: likely SoC variant revision, 0x3 for RV1106G3 */
	package = specification >> 5;
	specification &= 0x1f;

	/* for RV1106G3 i.e. '@' + 0x7 = 'G' */
	suffix[0] = specification > 1 ? '@' + specification : '\0';
	/* for RV1106G3 i.e. '0' + 0x3 = '3' */
	suffix[1] = package > 0 ? '0' + package : '\0';
	suffix[2] = '\0';

	printf("SoC:   RV%02x%02x%s\n", cpu_code[0], cpu_code[1], suffix);

	return 0;
}
