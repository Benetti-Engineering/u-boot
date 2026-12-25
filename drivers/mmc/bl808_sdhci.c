// SPDX-License-Identifier: GPL-2.0+
/*
 * Bouffalo Lab BL808 SDHCI driver
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <clk.h>
#include <dm.h>
#include <mmc.h>
#include <sdhci.h>
#include <linux/bitops.h>
#include <linux/err.h>

#define BL808_SDHCI_TX_CFG		0x118
#define  BL808_SDHCI_TX_INT_CLK_SEL	BIT(30)

struct bl808_sdhci_plat {
	struct mmc_config cfg;
	struct mmc mmc;
};

static int bl808_sdhci_bind(struct udevice *dev)
{
	struct bl808_sdhci_plat *plat = dev_get_plat(dev);

	return sdhci_bind(dev, &plat->mmc, &plat->cfg);
}

static int bl808_sdhci_probe(struct udevice *dev)
{
	struct mmc_uclass_priv *upriv = dev_get_uclass_priv(dev);
	struct bl808_sdhci_plat *plat = dev_get_plat(dev);
	struct sdhci_host *host = dev_get_priv(dev);
	struct clk_bulk clks;
	struct clk clk;
	ulong rate;
	int ret;

	host->name = dev->name;
	host->ioaddr = dev_read_addr_ptr(dev);
	if (!host->ioaddr)
		return -EINVAL;

	ret = clk_get_bulk(dev, &clks);
	if (ret)
		return ret;

	ret = clk_enable_bulk(&clks);
	if (ret)
		return ret;

	ret = clk_get_by_name(dev, "core", &clk);
	if (ret)
		return ret;

	rate = clk_get_rate(&clk);
	if (!rate || IS_ERR_VALUE(rate))
		return -EINVAL;
	/* The base clock reported by the capabilities is wrong */
	host->max_clk = rate;

	/* There is no interrupt at the end of busy, without a data transfer */
	host->quirks = SDHCI_QUIRK_BROKEN_R1B;

	ret = mmc_of_parse(dev, &plat->cfg);
	if (ret)
		return ret;

	host->mmc = &plat->mmc;
	host->mmc->priv = host;
	host->mmc->dev = dev;
	upriv->mmc = host->mmc;

	ret = sdhci_setup_cfg(&plat->cfg, host, plat->cfg.f_max, 0);
	if (ret)
		return ret;

	ret = sdhci_probe(dev);
	if (ret)
		return ret;

	/* Clock the outputs from the internal clock */
	sdhci_writel(host, sdhci_readl(host, BL808_SDHCI_TX_CFG) |
		     BL808_SDHCI_TX_INT_CLK_SEL, BL808_SDHCI_TX_CFG);

	return 0;
}

static const struct udevice_id bl808_sdhci_ids[] = {
	{ .compatible = "bflb,bl808-sdhci" },
	{ }
};

U_BOOT_DRIVER(bl808_sdhci) = {
	.name = "bl808_sdhci",
	.id = UCLASS_MMC,
	.of_match = bl808_sdhci_ids,
	.ops = &sdhci_ops,
	.bind = bl808_sdhci_bind,
	.probe = bl808_sdhci_probe,
	.priv_auto = sizeof(struct sdhci_host),
	.plat_auto = sizeof(struct bl808_sdhci_plat),
};
