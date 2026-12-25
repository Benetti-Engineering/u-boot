// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <asm/arch/hardware.h>
#include <asm/io.h>
#include <init.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/delay.h>

#define GLB_SWRST_CFG0			0x540
#define  GLB_SWRST_SDH			BIT(22)
#define GLB_GPIO_CFG(n)			(0x8c4 + (n) * 4)
#define  GLB_GPIO_INT_MASK		BIT(22)
#define  GLB_GPIO_FUNC			GENMASK(12, 8)
#define   GPIO_FUNC_SDH			0
#define   GPIO_FUNC_UART3		21
#define  GLB_GPIO_PU			BIT(4)
#define  GLB_GPIO_DRV			GENMASK(3, 2)
#define  GLB_GPIO_SMT			BIT(1)
#define  GLB_GPIO_IE			BIT(0)

/* There is no pinctrl driver, so set all the pins needed up to the kernel */
static void ox64_pinmux(unsigned int pin, unsigned int func, unsigned int drv)
{
	writel(GLB_GPIO_INT_MASK | FIELD_PREP(GLB_GPIO_FUNC, func) |
	       GLB_GPIO_PU | FIELD_PREP(GLB_GPIO_DRV, drv) | GLB_GPIO_SMT |
	       GLB_GPIO_IE, (void __iomem *)BL808_GLB_BASE + GLB_GPIO_CFG(pin));
}

int board_early_init_f(void)
{
	void __iomem *glb = (void __iomem *)BL808_GLB_BASE;
	int pin;

	/* Console, on pins 32 (TX) and 31 (RX) of the board */
	ox64_pinmux(16, GPIO_FUNC_UART3, 0);
	ox64_pinmux(17, GPIO_FUNC_UART3, 0);

	/* microSD card, its pads may be kept in their state since power up */
	clrbits_le32((void __iomem *)BL808_PDS_BASE + PDS_CTL5,
		     BIT(PDS_CTL5_GPIO_KEEP_EN));
	for (pin = 0; pin <= 5; pin++)
		ox64_pinmux(pin, GPIO_FUNC_SDH, 2);

	setbits_le32(glb + GLB_SWRST_CFG0, GLB_SWRST_SDH);
	udelay(10);
	clrbits_le32(glb + GLB_SWRST_CFG0, GLB_SWRST_SDH);

	return 0;
}
