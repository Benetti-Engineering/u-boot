// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * D-Robotics X5 glue for the Synopsys DWC Ethernet QoS driver
 */

#include <clk.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <malloc.h>
#include <net.h>
#include <phy_interface.h>
#include <regmap.h>
#include <reset.h>
#include <syscon.h>
#include <linux/bitops.h>

#include "dwc_eth_qos.h"

#define X5_ENET_CTRL			0x0
#define X5_ENET_CTRL_INTF		GENMASK(3, 0)
/* These include the enable bit of the interface clock */
#define X5_ENET_CTRL_INTF_RGMII		0x9
#define X5_ENET_CTRL_INTF_RMII		0xc

struct x5_eqos_data {
	struct clk_bulk clks;
	struct reset_ctl_bulk resets;
};

static struct x5_eqos_data *x5_eqos_data(struct udevice *dev)
{
	struct eth_pdata *pdata = dev_get_plat(dev);

	return pdata->priv_pdata;
}

static int x5_eqos_interface_init(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);
	struct regmap *hsio;
	u32 intf;

	switch (eqos->config->interface(dev)) {
	case PHY_INTERFACE_MODE_RGMII:
	case PHY_INTERFACE_MODE_RGMII_ID:
	case PHY_INTERFACE_MODE_RGMII_RXID:
	case PHY_INTERFACE_MODE_RGMII_TXID:
		intf = X5_ENET_CTRL_INTF_RGMII;
		break;
	case PHY_INTERFACE_MODE_RMII:
		intf = X5_ENET_CTRL_INTF_RMII;
		break;
	default:
		dev_err(dev, "unsupported PHY interface\n");
		return -EINVAL;
	}

	hsio = syscon_regmap_lookup_by_phandle(dev, "d-robotics,hsio");
	if (IS_ERR(hsio)) {
		dev_err(dev, "failed to get the HSIO syscon\n");
		return PTR_ERR(hsio);
	}

	return regmap_update_bits(hsio, X5_ENET_CTRL, X5_ENET_CTRL_INTF, intf);
}

static int x5_eqos_probe_resources(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);
	struct eth_pdata *pdata = dev_get_plat(dev);
	struct x5_eqos_data *data;
	int ret;

	ret = eqos_get_base_addr_dt(dev);
	if (ret)
		return ret;

	data = calloc(1, sizeof(*data));
	if (!data)
		return -ENOMEM;
	pdata->priv_pdata = data;

	ret = clk_get_bulk(dev, &data->clks);
	if (ret)
		goto err_free;

	/* The CSR clock, used for the 1 us tick */
	ret = clk_get_by_name(dev, "stmmaceth", &eqos->clk_master_bus);
	if (ret)
		goto err_release_clks;

	ret = reset_get_bulk(dev, &data->resets);
	if (ret && ret != -ENOTSUPP && ret != -ENOENT)
		goto err_release_clks;

	ret = x5_eqos_interface_init(dev);
	if (ret)
		goto err_release_resets;

	return 0;

err_release_resets:
	reset_release_bulk(&data->resets);
err_release_clks:
	clk_release_bulk(&data->clks);
err_free:
	free(data);
	pdata->priv_pdata = NULL;

	return ret;
}

static int x5_eqos_remove_resources(struct udevice *dev)
{
	struct x5_eqos_data *data = x5_eqos_data(dev);

	reset_release_bulk(&data->resets);
	clk_release_bulk(&data->clks);
	free(data);

	return 0;
}

static int x5_eqos_start_clks(struct udevice *dev)
{
	return clk_enable_bulk(&x5_eqos_data(dev)->clks);
}

static int x5_eqos_stop_clks(struct udevice *dev)
{
	return clk_disable_bulk(&x5_eqos_data(dev)->clks);
}

static int x5_eqos_start_resets(struct udevice *dev)
{
	return reset_deassert_bulk(&x5_eqos_data(dev)->resets);
}

static int x5_eqos_stop_resets(struct udevice *dev)
{
	return reset_assert_bulk(&x5_eqos_data(dev)->resets);
}

static ulong x5_eqos_get_tick_clk_rate(struct udevice *dev)
{
	struct eqos_priv *eqos = dev_get_priv(dev);

	return clk_get_rate(&eqos->clk_master_bus);
}

static struct eqos_ops eqos_x5_ops = {
	.eqos_inval_desc = eqos_inval_desc_generic,
	.eqos_flush_desc = eqos_flush_desc_generic,
	.eqos_inval_buffer = eqos_inval_buffer_generic,
	.eqos_flush_buffer = eqos_flush_buffer_generic,
	.eqos_probe_resources = x5_eqos_probe_resources,
	.eqos_remove_resources = x5_eqos_remove_resources,
	.eqos_stop_resets = x5_eqos_stop_resets,
	.eqos_start_resets = x5_eqos_start_resets,
	.eqos_stop_clks = x5_eqos_stop_clks,
	.eqos_start_clks = x5_eqos_start_clks,
	.eqos_calibrate_pads = eqos_null_ops,
	.eqos_disable_calibration = eqos_null_ops,
	/* The MAC divides the interface clock according to the speed itself */
	.eqos_set_tx_clk_speed = eqos_null_ops,
	.eqos_get_enetaddr = eqos_null_ops,
	.eqos_get_tick_clk_rate = x5_eqos_get_tick_clk_rate,
};

/*
 * config_mac_mdio: the largest CSR clock divider, which keeps MDC within
 * 2.5 MHz up to a 300 MHz APB clock.
 * axi_bus_width: the data bus of the controller is 128 bit wide.
 */
struct eqos_config __maybe_unused eqos_x5_config = {
	.reg_access_always_ok = false,
	.mdio_wait = 10,
	.swr_wait = 50,
	.config_mac = EQOS_MAC_RXQ_CTRL0_RXQ0EN_ENABLED_DCB,
	.config_mac_mdio = EQOS_MAC_MDIO_ADDRESS_CR_250_300,
	.axi_bus_width = EQOS_AXI_WIDTH_128,
	.interface = dev_read_phy_mode,
	.ops = &eqos_x5_ops,
};
