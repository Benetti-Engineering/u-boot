// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright Contributors to the U-Boot project.

#include <dm.h>
#include <dm/pinctrl.h>
#include <regmap.h>
#include <syscon.h>

#include "pinctrl-rockchip.h"
#include <dt-bindings/pinctrl/rockchip.h>

/*
 * All the pin configuration registers sit in the IOC GRF. Every bank has a
 * 32 KiB page of its own there, except for GPIO0 whose ports A/B and C/D are
 * in two different pages. Inside a page, the registers of bank n start at
 * n times the size taken by a bank.
 */
#define RV1126B_IOC_PAGE_SIZE		0x8000

#define RV1126B_MUX_BITS_PER_PIN	4
#define RV1126B_MUX_PINS_PER_REG	4

#define RV1126B_DRV_OFFSET		0x100
#define RV1126B_DRV_BANK_STRIDE		0x40
#define RV1126B_DRV_BITS_PER_PIN	8
#define RV1126B_DRV_PINS_PER_REG	2

#define RV1126B_PULL_OFFSET		0x300
#define RV1126B_PULL_BANK_STRIDE	0x10
#define RV1126B_PULL_BITS_PER_PIN	2
#define RV1126B_PULL_PINS_PER_REG	8

#define RV1126B_SMT_OFFSET		0x500
#define RV1126B_SMT_BANK_STRIDE		0x10
#define RV1126B_SMT_BITS_PER_PIN	1
#define RV1126B_SMT_PINS_PER_REG	8

static int rv1126b_ioc_page(struct rockchip_pin_bank *bank, int pin)
{
	if (bank->bank_num == 0 && pin < 16)
		return 0;

	return (bank->bank_num + 1) * RV1126B_IOC_PAGE_SIZE;
}

/* The upper half of the registers holds the write enables of the lower one */
static int rv1126b_write_field(struct rockchip_pin_bank *bank, int reg,
			       int shift, int width, u32 val)
{
	struct rockchip_pinctrl_priv *priv = bank->priv;
	u32 mask = GENMASK(width - 1, 0) << shift;

	return regmap_write(priv->regmap_base, reg,
			    mask << 16 | (val << shift & mask));
}

static int rv1126b_set_mux(struct rockchip_pin_bank *bank, int pin, int mux)
{
	int reg = bank->iomux[pin / 8].offset +
		  pin % 8 / RV1126B_MUX_PINS_PER_REG * 4;
	int shift = pin % RV1126B_MUX_PINS_PER_REG * RV1126B_MUX_BITS_PER_PIN;

	return rv1126b_write_field(bank, reg, shift, RV1126B_MUX_BITS_PER_PIN,
				   mux);
}

/*
 * The strength is in quarters of a drive level. Bits [1:0] of the register
 * field hold the quarters, bits [5:2] switch on the drivers which make up the
 * full levels: three of them are worth one level each, the last one two.
 */
static const u8 rv1126b_drv_levels[] = { 0x0, 0x1, 0x3, 0x7, 0xb, 0xf };

static int rv1126b_set_drive(struct rockchip_pin_bank *bank, int pin,
			     int strength)
{
	int level = strength / 4;
	int reg, shift;

	if (strength <= 0 || level >= ARRAY_SIZE(rv1126b_drv_levels))
		return -EINVAL;

	reg = rv1126b_ioc_page(bank, pin) + RV1126B_DRV_OFFSET +
	      bank->bank_num * RV1126B_DRV_BANK_STRIDE +
	      pin / RV1126B_DRV_PINS_PER_REG * 4;
	shift = pin % RV1126B_DRV_PINS_PER_REG * RV1126B_DRV_BITS_PER_PIN;

	return rv1126b_write_field(bank, reg, shift, RV1126B_DRV_BITS_PER_PIN,
				   rv1126b_drv_levels[level] << 2 |
				   strength % 4);
}

static int rv1126b_set_pull(struct rockchip_pin_bank *bank, int pin, int pull)
{
	int reg, shift, val;

	if (pull == PIN_CONFIG_BIAS_PULL_PIN_DEFAULT)
		return -EOPNOTSUPP;

	val = rockchip_translate_pull_value(bank->pull_type[pin / 8], pull);
	if (val < 0) {
		debug("unsupported pull setting %d\n", pull);
		return val;
	}

	reg = rv1126b_ioc_page(bank, pin) + RV1126B_PULL_OFFSET +
	      bank->bank_num * RV1126B_PULL_BANK_STRIDE +
	      pin / RV1126B_PULL_PINS_PER_REG * 4;
	shift = pin % RV1126B_PULL_PINS_PER_REG * RV1126B_PULL_BITS_PER_PIN;

	return rv1126b_write_field(bank, reg, shift, RV1126B_PULL_BITS_PER_PIN,
				   val);
}

static int rv1126b_set_schmitt(struct rockchip_pin_bank *bank, int pin,
			       int enable)
{
	int reg = rv1126b_ioc_page(bank, pin) + RV1126B_SMT_OFFSET +
		  bank->bank_num * RV1126B_SMT_BANK_STRIDE +
		  pin / RV1126B_SMT_PINS_PER_REG * 4;
	int shift = pin % RV1126B_SMT_PINS_PER_REG * RV1126B_SMT_BITS_PER_PIN;

	return rv1126b_write_field(bank, reg, shift, RV1126B_SMT_BITS_PER_PIN,
				   enable);
}

static struct rockchip_pin_bank rv1126b_pin_banks[] = {
	PIN_BANK_IOMUX_FLAGS_OFFSET(0, 32, "gpio0",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x0, 0x8, 0x8010, 0x8018),
	PIN_BANK_IOMUX_FLAGS_OFFSET(1, 32, "gpio1",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x10020, 0x10028, 0x10030, 0x10038),
	PIN_BANK_IOMUX_FLAGS_OFFSET(2, 32, "gpio2",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x18040, 0x18048, 0x18050, 0x18058),
	PIN_BANK_IOMUX_FLAGS_OFFSET(3, 32, "gpio3",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x20060, 0x20068, 0x20070, 0x20078),
	PIN_BANK_IOMUX_FLAGS_OFFSET(4, 32, "gpio4",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x28080, 0x28088, 0x28090, 0x28098),
	PIN_BANK_IOMUX_FLAGS_OFFSET(5, 32, "gpio5",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x300a0, 0x300a8, 0x300b0, 0x300b8),
	PIN_BANK_IOMUX_FLAGS_OFFSET(6, 32, "gpio6",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x380c0, 0x380c8, 0x380d0, 0x380d8),
	PIN_BANK_IOMUX_FLAGS_OFFSET(7, 32, "gpio7",
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    IOMUX_WIDTH_4BIT,
				    0x400e0, 0x400e8, 0x400f0, 0x400f8),
};

static const struct rockchip_pin_ctrl rv1126b_pin_ctrl = {
	.pin_banks		= rv1126b_pin_banks,
	.nr_banks		= ARRAY_SIZE(rv1126b_pin_banks),
	.set_mux		= rv1126b_set_mux,
	.set_pull		= rv1126b_set_pull,
	.set_drive		= rv1126b_set_drive,
	.set_schmitt		= rv1126b_set_schmitt,
};

static const struct udevice_id rv1126b_pinctrl_ids[] = {
	{
		.compatible = "rockchip,rv1126b-pinctrl",
		.data = (ulong)&rv1126b_pin_ctrl
	},
	{ }
};

U_BOOT_DRIVER(rockchip_rv1126b_pinctrl) = {
	.name		= "rockchip_rv1126b_pinctrl",
	.id		= UCLASS_PINCTRL,
	.of_match	= rv1126b_pinctrl_ids,
	.priv_auto	= sizeof(struct rockchip_pinctrl_priv),
	.ops		= &rockchip_pinctrl_ops,
#if CONFIG_IS_ENABLED(OF_REAL)
	.bind		= dm_scan_fdt_dev,
#endif
	.probe		= rockchip_pinctrl_probe,
};
