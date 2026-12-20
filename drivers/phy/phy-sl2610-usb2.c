// SPDX-License-Identifier: GPL-2.0-only
/*
 * Synaptics SL2610 USB2 PHY driver
 *
 * Based on the Synaptics Astra SDK driver by Benson Gui.
 */

#include <clk.h>
#include <dm.h>
#include <generic-phy.h>
#include <reset.h>
#include <asm/io.h>
#include <dm/device_compat.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/delay.h>

#define SL2610_USB_PHY_CTRL0		0x0
#define  SL2610_CTRL0_TXVREFTUNE	GENMASK(27, 24)
#define SL2610_USB_PHY_CTRL1		0x4
#define  SL2610_CTRL1_DPPULLDOWN	BIT(27)
#define  SL2610_CTRL1_DMPULLDOWN	BIT(28)
#define  SL2610_CTRL1_IDDIG		BIT(29)
#define SL2610_USB_PHY_CTRL2		0x8
#define  SL2610_CTRL2_SIDDQ		BIT(1)

struct sl2610_usb2_phy {
	void __iomem *base;
	struct clk clk;
	struct reset_ctl rst;
};

static int sl2610_usb2_phy_power_on(struct phy *phy)
{
	struct sl2610_usb2_phy *priv = dev_get_priv(phy->dev);
	int ret;

	ret = clk_enable(&priv->clk);
	if (ret)
		return ret;

	ret = reset_deassert(&priv->rst);
	if (ret) {
		clk_disable(&priv->clk);
		return ret;
	}
	udelay(100);

	clrbits_le32(priv->base + SL2610_USB_PHY_CTRL2, SL2610_CTRL2_SIDDQ);

	/* HS DC voltage level adjustment, as set by the vendor SDK */
	clrsetbits_le32(priv->base + SL2610_USB_PHY_CTRL0,
			SL2610_CTRL0_TXVREFTUNE,
			FIELD_PREP(SL2610_CTRL0_TXVREFTUNE, 0xf));

	return 0;
}

static int sl2610_usb2_phy_power_off(struct phy *phy)
{
	struct sl2610_usb2_phy *priv = dev_get_priv(phy->dev);

	setbits_le32(priv->base + SL2610_USB_PHY_CTRL2, SL2610_CTRL2_SIDDQ);

	return clk_disable(&priv->clk);
}

static int sl2610_usb2_phy_set_mode(struct phy *phy, enum phy_mode mode,
				    int submode)
{
	struct sl2610_usb2_phy *priv = dev_get_priv(phy->dev);
	u32 pulldowns = SL2610_CTRL1_DPPULLDOWN | SL2610_CTRL1_DMPULLDOWN;

	switch (mode) {
	case PHY_MODE_USB_HOST:
		clrsetbits_le32(priv->base + SL2610_USB_PHY_CTRL1,
				SL2610_CTRL1_IDDIG, pulldowns);
		break;
	case PHY_MODE_USB_DEVICE:
		clrsetbits_le32(priv->base + SL2610_USB_PHY_CTRL1,
				pulldowns, SL2610_CTRL1_IDDIG);
		break;
	case PHY_MODE_USB_OTG:
		break;
	default:
		return -EINVAL;
	}

	return 0;
}

static const struct phy_ops sl2610_usb2_phy_ops = {
	.power_on	= sl2610_usb2_phy_power_on,
	.power_off	= sl2610_usb2_phy_power_off,
	.set_mode	= sl2610_usb2_phy_set_mode,
};

static int sl2610_usb2_phy_probe(struct udevice *dev)
{
	struct sl2610_usb2_phy *priv = dev_get_priv(dev);
	int ret;

	priv->base = dev_read_addr_ptr(dev);
	if (!priv->base)
		return -EINVAL;

	ret = clk_get_by_index(dev, 0, &priv->clk);
	if (ret) {
		dev_err(dev, "failed to get clock: %d\n", ret);
		return ret;
	}

	ret = reset_get_by_index(dev, 0, &priv->rst);
	if (ret) {
		dev_err(dev, "failed to get reset: %d\n", ret);
		return ret;
	}

	return 0;
}

static const struct udevice_id sl2610_usb2_phy_ids[] = {
	{ .compatible = "syna,sl2610-usb2-phy" },
	{ }
};

U_BOOT_DRIVER(sl2610_usb2_phy) = {
	.name		= "sl2610-usb2-phy",
	.id		= UCLASS_PHY,
	.of_match	= sl2610_usb2_phy_ids,
	.ops		= &sl2610_usb2_phy_ops,
	.probe		= sl2610_usb2_phy_probe,
	.priv_auto	= sizeof(struct sl2610_usb2_phy),
};
