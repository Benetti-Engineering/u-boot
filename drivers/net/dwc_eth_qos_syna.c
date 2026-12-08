// SPDX-License-Identifier: GPL-2.0
/*
 * Synaptics SL2610 DWMAC / DWC EQOS platform glue
 *
 * Copyright (C) 2026 Synaptics Incorporated
 *
 */

#include <clk.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/err.h>
#include <linux/kernel.h>
#include <log.h>
#include <net.h>
#include <phy.h>
#include <regmap.h>
#include <reset.h>
#include <syscon.h>

#include "dwc_eth_qos.h"

#define CTL_PHY_INTF_SEL		GENMASK(4, 1)
#define CTL_PHY_INTF_RGMII		FIELD_PREP(CTL_PHY_INTF_SEL, PHY_INTF_SEL_RGMII)
#define CTL_PHY_INTF_RMII		FIELD_PREP(CTL_PHY_INTF_SEL, PHY_INTF_SEL_RMII)

/* PHY interface encodings used by the system controller. */
#define PHY_INTF_SEL_RGMII		1
#define PHY_INTF_SEL_RMII		4

#define SYNA_RGMII0_CTRL		0xa18
#define SYNA_RGMII1_CTRL		0xa3c
#define SYNA_TW_PORT_CTRL		0xa04
#define SYNA_MDIO_MASTER_SEL		BIT(4)

struct syna_dwmac {
	struct regmap *regmap;
	u32 rgmii_ctl;
	u32 mdio_sel;
	bool has_mdio;
};

static int syna_dwmac_set_phy_intf_sel(struct syna_dwmac *dwmac,
				       phy_interface_t interface)
{
	u32 phyif;

	switch (interface) {
	case PHY_INTERFACE_MODE_RMII:
		phyif = CTL_PHY_INTF_RMII;
		break;
	case PHY_INTERFACE_MODE_RGMII:
	case PHY_INTERFACE_MODE_RGMII_ID:
	case PHY_INTERFACE_MODE_RGMII_RXID:
	case PHY_INTERFACE_MODE_RGMII_TXID:
		phyif = CTL_PHY_INTF_RGMII;
		break;
	default:
		return -EINVAL;
	}

	return regmap_update_bits(dwmac->regmap, dwmac->rgmii_ctl,
				  CTL_PHY_INTF_SEL, phyif);
}

static int syna_dwmac_set_mdio_master(struct syna_dwmac *dwmac)
{
	/* Only the MAC providing the shared external MDIO bus selects its master. */
	if (!dwmac->has_mdio)
		return 0;

	return regmap_update_bits(dwmac->regmap, SYNA_TW_PORT_CTRL,
				  SYNA_MDIO_MASTER_SEL, dwmac->mdio_sel);
}

static int eqos_start_clks_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);
	ulong rate;
	int ret;

	ret = clk_enable(&eqos->clk_master_bus);
	if (ret)
		return ret;

	rate = clk_get_rate(&eqos->clk_master_bus);
	if (!rate) {
		dev_err(dev, "master_bus clock rate is 0\n");
		clk_disable(&eqos->clk_master_bus);
		return -EIO;
	}

	ret = clk_enable(&eqos->clk_slave_bus);
	if (ret) {
		clk_disable(&eqos->clk_master_bus);
		return ret;
	}

	ret = clk_enable(&eqos->clk_ptp_ref);
	if (ret) {
		clk_disable(&eqos->clk_slave_bus);
		clk_disable(&eqos->clk_master_bus);
		return ret;
	}

	return 0;
}

static int eqos_stop_clks_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);

	clk_disable(&eqos->clk_ptp_ref);
	clk_disable(&eqos->clk_slave_bus);
	clk_disable(&eqos->clk_master_bus);

	return 0;
}

static int eqos_start_resets_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	struct syna_dwmac *dwmac = pdata->priv_pdata;
	int ret;

	ret = syna_dwmac_set_mdio_master(dwmac);
	if (ret)
		return ret;

	ret = syna_dwmac_set_phy_intf_sel(dwmac, pdata->phy_interface);
	if (ret)
		return ret;

	/* delay is ignored for non-sticky bits */
	return reset_reset(&eqos->reset_ctl, 0);
}

static int eqos_stop_resets_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);

	return reset_assert(&eqos->reset_ctl);
}

static ulong eqos_get_tick_clk_rate_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);

	return clk_get_rate(&eqos->clk_master_bus);
}

static int eqos_remove_resources_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	struct syna_dwmac *dwmac = pdata->priv_pdata;

	if (!dwmac)
		return 0;

	reset_free(&eqos->reset_ctl);

	free(dwmac);
	pdata->priv_pdata = NULL;

	return 0;
}

static int eqos_probe_resources_syna(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	struct syna_dwmac *dwmac;
	int ret;

	ret = eqos_get_base_addr_dt(dev);
	if (ret) {
		dev_err(dev, "eqos_get_base_addr_dt failed: %d\n", ret);
		return ret;
	}

	dwmac = calloc(1, sizeof(*dwmac));
	if (!dwmac)
		return -ENOMEM;

	pdata->priv_pdata = dwmac;

	pdata->phy_interface = eqos->config->interface(dev);
	if (pdata->phy_interface == PHY_INTERFACE_MODE_NA) {
		dev_err(dev, "Invalid PHY interface mode\n");
		ret = -EINVAL;
		goto err_free_dwmac;
	}

	dwmac->regmap = syscon_regmap_lookup_by_phandle_args(dev, "syna,syscon",
							     1, &dwmac->rgmii_ctl);
	if (IS_ERR(dwmac->regmap)) {
		dev_err(dev, "Failed to get syscon regmap: %ld\n",
			PTR_ERR(dwmac->regmap));
		ret = PTR_ERR(dwmac->regmap);
		dwmac->regmap = NULL;
		goto err_free_dwmac;
	}

	/* Interface-control offsets identify the hardware MAC, unlike aliases. */
	switch (dwmac->rgmii_ctl) {
	case SYNA_RGMII0_CTRL:
		dwmac->mdio_sel = 0;
		break;
	case SYNA_RGMII1_CTRL:
		dwmac->mdio_sel = SYNA_MDIO_MASTER_SEL;
		break;
	default:
		dev_err(dev, "Unknown Ethernet interface register %#x\n",
			dwmac->rgmii_ctl);
		ret = -EINVAL;
		goto err_free_dwmac;
	}

	/* Only the MAC with an enabled MDIO child drives the shared bus. */
	dwmac->has_mdio = ofnode_is_enabled(ofnode_find_subnode(dev_ofnode(dev),
								"mdio"));

	ret = reset_get_by_name(dev, "stmmaceth", &eqos->reset_ctl);
	if (ret) {
		dev_err(dev, "Failed to get stmmaceth reset: %d\n", ret);
		goto err_free_dwmac;
	}

	ret = clk_get_by_name(dev, "pclk", &eqos->clk_master_bus);
	if (ret) {
		dev_err(dev, "clk_get_by_name(pclk) failed: %d\n", ret);
		goto err_free_reset;
	}

	ret = clk_get_by_name(dev, "stmmaceth", &eqos->clk_slave_bus);
	if (ret) {
		dev_err(dev, "clk_get_by_name(stmmaceth) failed: %d\n", ret);
		goto err_free_reset;
	}

	ret = clk_get_by_name(dev, "ptp_ref", &eqos->clk_ptp_ref);
	if (ret) {
		dev_err(dev, "clk_get_by_name(ptp_ref) failed: %d\n", ret);
		goto err_free_reset;
	}

	return 0;

err_free_reset:
	reset_free(&eqos->reset_ctl);
err_free_dwmac:
	free(dwmac);
	pdata->priv_pdata = NULL;

	return ret;
}

static struct eqos_ops eqos_syna_ops = {
	.eqos_inval_desc = eqos_inval_desc_generic,
	.eqos_flush_desc = eqos_flush_desc_generic,
	.eqos_inval_buffer = eqos_inval_buffer_generic,
	.eqos_flush_buffer = eqos_flush_buffer_generic,
	.eqos_probe_resources = eqos_probe_resources_syna,
	.eqos_remove_resources = eqos_remove_resources_syna,
	.eqos_stop_resets = eqos_stop_resets_syna,
	.eqos_start_resets = eqos_start_resets_syna,
	.eqos_stop_clks = eqos_stop_clks_syna,
	.eqos_start_clks = eqos_start_clks_syna,
	.eqos_calibrate_pads = eqos_null_ops,
	.eqos_disable_calibration = eqos_null_ops,
	.eqos_set_tx_clk_speed = eqos_null_ops,
	.eqos_get_enetaddr = eqos_null_ops,
	.eqos_get_tick_clk_rate = eqos_get_tick_clk_rate_syna,
};

struct eqos_config eqos_syna_config = {
	.reg_access_always_ok = false,
	.mdio_wait = 10,
	.swr_wait = 200,
	.config_mac = EQOS_MAC_RXQ_CTRL0_RXQ0EN_ENABLED_DCB,
	.config_mac_mdio = EQOS_MAC_MDIO_ADDRESS_CR_20_35,
	.axi_bus_width = EQOS_AXI_WIDTH_32,
	.interface = dev_read_phy_mode,
	.ops = &eqos_syna_ops,
};
