// SPDX-License-Identifier: GPL-2.0+
/*
 * Espressif ESP32-S31 extensions to the Synopsys DesignWare MMC driver
 *
 * The controller has no clock or reset provider of its own in U-Boot: its
 * bus clock gate and its function clock live in HP_SYS_CLKRST, its reset and
 * the power control of its FIFO memory in CNNT_SYS, and both blocks are
 * reached through their phandles, as the Linux driver does for the function
 * clock.
 */

#include <clk.h>
#include <dm.h>
#include <dwmmc.h>
#include <errno.h>
#include <asm/io.h>
#include <dm/device_compat.h>
#include <dm/ofnode.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/kernel.h>

/* HP_SYS_CLKRST */
#define ESP32S31_SDIO_HOST_CTRL0		0x0c0
#define ESP32S31_SDMMC_SYS_CLK_EN		BIT(0)
#define ESP32S31_SDIO_HS_MODE			BIT(1)
#define ESP32S31_SDIO_LS_CLK_SRC_SEL		BIT(2)
#define ESP32S31_SDIO_LS_CLK_EN			BIT(3)

#define ESP32S31_SDIO_HOST_FUNC_CTRL0		0x0c4
#define ESP32S31_SDIO_LS_CLK_EDGE_CFG_UPDATE	BIT(0)
#define ESP32S31_SDIO_LS_CLK_EDGE_L		GENMASK(4, 1)
#define ESP32S31_SDIO_LS_CLK_EDGE_H		GENMASK(8, 5)
#define ESP32S31_SDIO_LS_CLK_EDGE_N		GENMASK(12, 9)
#define ESP32S31_SDIO_LS_SLF_CLK_EDGE_SEL	GENMASK(15, 13)
#define ESP32S31_SDIO_LS_DRV_CLK_EDGE_SEL	GENMASK(18, 16)
#define ESP32S31_SDIO_LS_SAM_CLK_EDGE_SEL	GENMASK(21, 19)
#define ESP32S31_SDIO_LS_SLF_CLK_EN		BIT(22)
#define ESP32S31_SDIO_LS_DRV_CLK_EN		BIT(23)
#define ESP32S31_SDIO_LS_SAM_CLK_EN		BIT(24)

/* CNNT_SYS */
#define ESP32S31_SDMMC_MEM_LP_CTRL		0x010
#define ESP32S31_SDMMC_MEM_LP_EN		BIT(2)
#define ESP32S31_SDMMC_MEM_LP_FORCE_CTRL	BIT(3)

#define ESP32S31_HP_SDMMC_CTRL			0x038
#define ESP32S31_SDMMC_RST_EN			BIT(30)

/* The function clock divider counts the periods of its source in 4 bits. */
#define ESP32S31_SDIO_LS_CLK_DIV_MAX		16
/* Phase of the drive clock, in periods of the source: the vendor default. */
#define ESP32S31_SDIO_LS_DRV_CLK_EDGE		1

#define ESP32S31_DWMCI_CLOCK_MIN		400000
#define ESP32S31_DWMCI_CLOCK_DEFAULT		50000000
#define ESP32S31_DWMCI_FIFO_MIN			8
#define ESP32S31_DWMCI_FIFO_MAX			4096

/*
 * The DesignWare driver keeps one DMA descriptor every 8 blocks of a command
 * on the stack, used or not, which with the default limit of 65535 blocks is
 * more than the whole internal RAM U-Boot runs from. 128 blocks are 64 KiB
 * of data and 1 KiB of stack.
 */
#define ESP32S31_DWMCI_MAX_BLK_COUNT		128

struct esp32s31_dwmci_plat {
	struct mmc_config cfg;
	struct mmc mmc;
};

struct esp32s31_dwmci_priv {
	struct dwmci_host host;
	void __iomem *clkrst;
	void __iomem *cnnt_sys;
	u32 clock_frequency;
	u32 f_max;
};

static void __iomem *esp32s31_dwmci_syscon(struct udevice *dev,
					   const char *propname)
{
	struct ofnode_phandle_args args;
	fdt_addr_t addr;

	if (dev_read_phandle_with_args(dev, propname, NULL, 0, 0, &args))
		return NULL;

	addr = ofnode_get_addr(args.node);
	if (addr == FDT_ADDR_T_NONE)
		return NULL;

	return (void __iomem *)(uintptr_t)addr;
}

static int esp32s31_dwmci_of_to_plat(struct udevice *dev)
{
	struct esp32s31_dwmci_priv *priv = dev_get_priv(dev);
	struct dwmci_host *host = &priv->host;
	u32 fifo_depth;

	host->ioaddr = dev_read_addr_ptr(dev);
	if (!host->ioaddr)
		return -EINVAL;

	priv->clkrst = esp32s31_dwmci_syscon(dev, "esp,clkrst");
	priv->cnnt_sys = esp32s31_dwmci_syscon(dev, "esp,cnnt-sys");
	if (!priv->clkrst || !priv->cnnt_sys)
		return -EINVAL;

	/* Without fifo-depth the DesignWare driver reads it from the core. */
	if (!dev_read_u32(dev, "fifo-depth", &fifo_depth)) {
		if (fifo_depth < ESP32S31_DWMCI_FIFO_MIN ||
		    fifo_depth > ESP32S31_DWMCI_FIFO_MAX)
			return -EINVAL;

		host->fifoth_val = MSIZE(0x2) |
				   RX_WMARK(fifo_depth / 2 - 1) |
				   TX_WMARK(fifo_depth / 2);
	}

	host->buswidth = dev_read_u32_default(dev, "bus-width", 4);
	if (host->buswidth != 1 && host->buswidth != 4)
		return -EINVAL;

	priv->clock_frequency = ESP32S31_DWMCI_CLOCK_DEFAULT;
	dev_read_u32(dev, "clock-frequency", &priv->clock_frequency);
	priv->f_max = dev_read_u32_default(dev, "max-frequency", 0);
	if (priv->clock_frequency < ESP32S31_DWMCI_CLOCK_MIN ||
	    (priv->f_max && priv->f_max < ESP32S31_DWMCI_CLOCK_MIN))
		return -EINVAL;

	host->fifo_mode = dev_read_bool(dev, "fifo-mode");
	host->name = dev->name;
	host->dev_index = 0;
	host->priv = priv;

	return 0;
}

/*
 * Set up the function clock, which the controller then divides further for
 * the card: the source divided by an integer, with the phases of the drive
 * and sample clocks counted in periods of the source.
 */
static int esp32s31_dwmci_clk_setup(struct udevice *dev)
{
	struct esp32s31_dwmci_priv *priv = dev_get_priv(dev);
	struct dwmci_host *host = &priv->host;
	ulong src_rate;
	struct clk clk;
	u32 div;
	int ret;

	ret = clk_get_by_name(dev, "func_clk_src", &clk);
	if (ret)
		return ret;

	ret = clk_enable(&clk);
	if (ret && ret != -ENOSYS)
		return ret;

	src_rate = clk_get_rate(&clk);
	if (IS_ERR_VALUE(src_rate) || src_rate < priv->clock_frequency)
		return -EINVAL;

	div = DIV_ROUND_UP(src_rate, priv->clock_frequency);
	if (div > ESP32S31_SDIO_LS_CLK_DIV_MAX)
		return -EINVAL;

	host->bus_hz = src_rate / div;

	/* Keep the FIFO memory powered. */
	clrsetbits_le32(priv->cnnt_sys + ESP32S31_SDMMC_MEM_LP_CTRL,
			ESP32S31_SDMMC_MEM_LP_FORCE_CTRL |
			ESP32S31_SDMMC_MEM_LP_EN,
			ESP32S31_SDMMC_MEM_LP_FORCE_CTRL);

	/* Bus clock on, function clock from the MPLL, source 0. */
	clrsetbits_le32(priv->clkrst + ESP32S31_SDIO_HOST_CTRL0,
			ESP32S31_SDIO_HS_MODE | ESP32S31_SDIO_LS_CLK_SRC_SEL,
			ESP32S31_SDMMC_SYS_CLK_EN | ESP32S31_SDIO_LS_CLK_EN |
			(div == 1 ? ESP32S31_SDIO_HS_MODE : 0));

	clrsetbits_le32(priv->clkrst + ESP32S31_SDIO_HOST_FUNC_CTRL0,
			ESP32S31_SDIO_LS_CLK_EDGE_L |
			ESP32S31_SDIO_LS_CLK_EDGE_H |
			ESP32S31_SDIO_LS_CLK_EDGE_N |
			ESP32S31_SDIO_LS_SLF_CLK_EDGE_SEL |
			ESP32S31_SDIO_LS_DRV_CLK_EDGE_SEL |
			ESP32S31_SDIO_LS_SAM_CLK_EDGE_SEL,
			FIELD_PREP(ESP32S31_SDIO_LS_CLK_EDGE_L, div - 1) |
			FIELD_PREP(ESP32S31_SDIO_LS_CLK_EDGE_H,
				   div > 1 ? div / 2 - 1 : 0) |
			FIELD_PREP(ESP32S31_SDIO_LS_CLK_EDGE_N, div - 1) |
			FIELD_PREP(ESP32S31_SDIO_LS_DRV_CLK_EDGE_SEL,
				   ESP32S31_SDIO_LS_DRV_CLK_EDGE) |
			ESP32S31_SDIO_LS_SLF_CLK_EN |
			ESP32S31_SDIO_LS_DRV_CLK_EN |
			ESP32S31_SDIO_LS_SAM_CLK_EN);

	/* Latch the divider and the phases. */
	setbits_le32(priv->clkrst + ESP32S31_SDIO_HOST_FUNC_CTRL0,
		     ESP32S31_SDIO_LS_CLK_EDGE_CFG_UPDATE);
	clrbits_le32(priv->clkrst + ESP32S31_SDIO_HOST_FUNC_CTRL0,
		     ESP32S31_SDIO_LS_CLK_EDGE_CFG_UPDATE);

	/* Reset the controller, now that it is clocked. */
	setbits_le32(priv->cnnt_sys + ESP32S31_HP_SDMMC_CTRL,
		     ESP32S31_SDMMC_RST_EN);
	udelay(10);
	clrbits_le32(priv->cnnt_sys + ESP32S31_HP_SDMMC_CTRL,
		     ESP32S31_SDMMC_RST_EN);
	udelay(10);

	return 0;
}

static int esp32s31_dwmci_probe(struct udevice *dev)
{
	struct esp32s31_dwmci_plat *plat = dev_get_plat(dev);
	struct mmc_uclass_priv *upriv = dev_get_uclass_priv(dev);
	struct esp32s31_dwmci_priv *priv = dev_get_priv(dev);
	struct dwmci_host *host = &priv->host;
	u32 clock_max;
	int ret;

	ret = esp32s31_dwmci_clk_setup(dev);
	if (ret) {
		dev_err(dev, "failed to set up the clocks, ret %d\n", ret);
		return ret;
	}

	clock_max = host->bus_hz;
	if (priv->f_max)
		clock_max = min(clock_max, priv->f_max);

	dwmci_setup_cfg(&plat->cfg, host, clock_max, ESP32S31_DWMCI_CLOCK_MIN);
	/* The DesignWare driver claims 4 bits for every width but 8. */
	if (host->buswidth == 1)
		plat->cfg.host_caps &= ~MMC_MODE_4BIT;
	plat->cfg.b_max = min_t(uint, plat->cfg.b_max,
				ESP32S31_DWMCI_MAX_BLK_COUNT);
	/* The DesignWare driver always claims the high speed modes. */
	if (!dev_read_bool(dev, "cap-sd-highspeed"))
		plat->cfg.host_caps &= ~MMC_CAP(SD_HS);
	if (!dev_read_bool(dev, "cap-mmc-highspeed"))
		plat->cfg.host_caps &= ~(MMC_CAP(MMC_HS) | MMC_CAP(MMC_HS_52));

	host->mmc = &plat->mmc;
	host->mmc->priv = host;
	host->mmc->dev = dev;
	upriv->mmc = host->mmc;

	return dwmci_probe(dev);
}

static int esp32s31_dwmci_bind(struct udevice *dev)
{
	struct esp32s31_dwmci_plat *plat = dev_get_plat(dev);

	return dwmci_bind(dev, &plat->mmc, &plat->cfg);
}

static const struct udevice_id esp32s31_dwmci_ids[] = {
	{ .compatible = "esp,esp32s31-dw-mshc" },
	{ }
};

U_BOOT_DRIVER(esp32s31_dwmci) = {
	.name		= "esp32s31_dwmci",
	.id		= UCLASS_MMC,
	.of_match	= esp32s31_dwmci_ids,
	.of_to_plat	= esp32s31_dwmci_of_to_plat,
	.ops		= &dm_dwmci_ops,
	.bind		= esp32s31_dwmci_bind,
	.probe		= esp32s31_dwmci_probe,
	.priv_auto	= sizeof(struct esp32s31_dwmci_priv),
	.plat_auto	= sizeof(struct esp32s31_dwmci_plat),
};
