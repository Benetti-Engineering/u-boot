// SPDX-License-Identifier: GPL-2.0+
/*
 * Espressif ESP32-S31 pin controller
 *
 * Only the pads with a dedicated path to a peripheral of the connectivity
 * subsystem are handled, and of those only the ones of SD/MMC slot 0. All
 * the other pads are left as the ROM and the SPL set them.
 */

#include <dm.h>
#include <errno.h>
#include <asm/io.h>
#include <dm/device_compat.h>
#include <dm/pinctrl.h>
#include <dt-bindings/pinctrl/esp32s31-iomux.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/kernel.h>

/*
 * Pad registers of the connectivity subsystem: one per dedicated pad, in
 * GPIO order from GPIO13. They replace the ones of the IO MUX while the
 * subsystem owns its pads.
 */
#define ESP32S31_CNNT_PAD(pin)		(((pin) - 13) * 4)
#define ESP32S31_CNNT_PAD_FUN_WPD	BIT(6)
#define ESP32S31_CNNT_PAD_FUN_WPU	BIT(7)
#define ESP32S31_CNNT_PAD_FUN_IE	BIT(8)
#define ESP32S31_CNNT_PAD_FUN_DRV	GENMASK(10, 9)

#define ESP32S31_CNNT_CTRL		0x3f4
#define ESP32S31_CNNT_CTRL_SDIO_DED_SEL	BIT(0)

#define ESP32S31_SDMMC_FIRST_PIN	20
#define ESP32S31_SDMMC_LAST_PIN		25

struct esp32s31_pinctrl_priv {
	void __iomem *cnnt;
};

/* Drive strengths of the two-bit FUN_DRV field, in mA */
static const u32 esp32s31_drive_strengths[] = { 5, 10, 20, 40 };

static int esp32s31_pinctrl_pad_config(struct udevice *config, u32 *val)
{
	u32 strength, drv;

	/* Reset value of the field: 20 mA */
	drv = 2;
	if (!dev_read_u32(config, "drive-strength", &strength)) {
		for (drv = 0; drv < ARRAY_SIZE(esp32s31_drive_strengths); drv++)
			if (esp32s31_drive_strengths[drv] == strength)
				break;
		if (drv == ARRAY_SIZE(esp32s31_drive_strengths))
			return -EINVAL;
	}

	*val = FIELD_PREP(ESP32S31_CNNT_PAD_FUN_DRV, drv);
	if (dev_read_bool(config, "input-enable"))
		*val |= ESP32S31_CNNT_PAD_FUN_IE;
	if (dev_read_bool(config, "bias-pull-up"))
		*val |= ESP32S31_CNNT_PAD_FUN_WPU;
	if (dev_read_bool(config, "bias-pull-down"))
		*val |= ESP32S31_CNNT_PAD_FUN_WPD;

	return 0;
}

static int esp32s31_pinctrl_set_state(struct udevice *dev,
				      struct udevice *config)
{
	struct esp32s31_pinctrl_priv *priv = dev_get_priv(dev);
	u32 pinmux, pin, func, val;
	int i, count, ret;

	count = dev_read_size(config, "pinmux");
	if (count < 0)
		return 0;
	count /= sizeof(u32);

	ret = esp32s31_pinctrl_pad_config(config, &val);
	if (ret) {
		dev_err(dev, "%s: invalid drive strength\n", config->name);
		return ret;
	}

	for (i = 0; i < count; i++) {
		ret = dev_read_u32_index(config, "pinmux", i, &pinmux);
		if (ret)
			return ret;

		pin = pinmux >> ESP_PINMUX_PIN_SHIFT;
		func = pinmux & GENMASK(ESP_PINMUX_PIN_SHIFT - 1, 0);
		if (func != ESP_FUNC_S31_SDMMC_ID ||
		    pin < ESP32S31_SDMMC_FIRST_PIN ||
		    pin > ESP32S31_SDMMC_LAST_PIN) {
			dev_err(dev, "%s: function %u is not supported on GPIO%u\n",
				config->name, func, pin);
			return -EINVAL;
		}

		clrsetbits_le32(priv->cnnt + ESP32S31_CNNT_PAD(pin),
				ESP32S31_CNNT_PAD_FUN_WPD |
				ESP32S31_CNNT_PAD_FUN_WPU |
				ESP32S31_CNNT_PAD_FUN_IE |
				ESP32S31_CNNT_PAD_FUN_DRV, val);
	}

	/* Hand the SD/MMC pads over to their dedicated path. */
	if (count)
		setbits_le32(priv->cnnt + ESP32S31_CNNT_CTRL,
			     ESP32S31_CNNT_CTRL_SDIO_DED_SEL);

	return 0;
}

static int esp32s31_pinctrl_probe(struct udevice *dev)
{
	struct esp32s31_pinctrl_priv *priv = dev_get_priv(dev);

	priv->cnnt = dev_read_addr_name_ptr(dev, "cnnt");
	if (!priv->cnnt)
		return -EINVAL;

	return 0;
}

static const struct pinctrl_ops esp32s31_pinctrl_ops = {
	.set_state = esp32s31_pinctrl_set_state,
};

static const struct udevice_id esp32s31_pinctrl_ids[] = {
	{ .compatible = "esp,esp32s31-pinctrl" },
	{ }
};

U_BOOT_DRIVER(esp32s31_pinctrl) = {
	.name		= "esp32s31_pinctrl",
	.id		= UCLASS_PINCTRL,
	.of_match	= esp32s31_pinctrl_ids,
	.ops		= &esp32s31_pinctrl_ops,
	.probe		= esp32s31_pinctrl_probe,
	.priv_auto	= sizeof(struct esp32s31_pinctrl_priv),
};
