// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Clock driver for the HPS and DSP clock modules of the D-Robotics X5
 *
 * Preserve firmware PLL settings except for starting an unused display PLL.
 */

#include <clk-uclass.h>
#include <dm.h>
#include <dm/device_compat.h>
#include <regmap.h>
#include <syscon.h>
#include <asm/io.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/iopoll.h>
#include <linux/kernel.h>
#include <linux/math64.h>

#include <dt-bindings/clock/d-robotics,x5-crm.h>

#define X5_DISP_PLL			0x30
#define X5_PLL_OUTPUTS			GENMASK(23, 22)
#define X5_MIX_RESET			0x9c
#define X5_BT1120_BIT			BIT(4)
#define X5_OSC_RATE			24000000
/* The oscillator, as parent of a gate */
#define X5_OSC				0xff

/* PLLs */
#define X5_PLL_CFG			0x0
#define X5_PLL_CFG_PREDIV		GENMASK(10, 6)
#define X5_PLL_FBDIV			0x4
#define X5_PLL_FBDIV_MINT		GENMASK(25, 16)
#define X5_PLL_FBDIV_FRAC		GENMASK(15, 0)
#define X5_PLL_POSTDIV			0x8
#define X5_PLL_POSTDIV_R_DIVVCO		GENMASK(21, 18)
#define X5_PLL_POSTDIV_R_DIV		GENMASK(17, 12)
#define X5_PLL_POSTDIV_P_DIVVCO		GENMASK(11, 8)
#define X5_PLL_POSTDIV_P_DIV		GENMASK(7, 2)

#define X5_PLL_MINT_OFFSET		16
#define X5_PLL_FRAC_BITS		16

/* Clock generators */
#define X5_HPS_GEN(n)			(0x1000 + (n) * 0x20)
#define X5_GEN_EN			BIT(28)
#define X5_GEN_MUX			GENMASK(26, 24)
#define X5_GEN_PREDIV			GENMASK(18, 16)
#define X5_GEN_POSTDIV			GENMASK(5, 0)
#define X5_GEN_PREDIV_MAX		8
#define X5_GEN_POSTDIV_MAX		64

/* Gates */
#define X5_HSIO_GATE			0xa0
#define X5_LSIO0_GATE			0xa8

/* NoC port idle handshake, 32 ports per register */
#define X5_NOC_IDLE_REQ(n)		(0x0 + (n) * 4)
#define X5_NOC_IDLE_STATUS(n)		(0x8 + (n) * 4)
#define X5_NOC_TIMEOUT_MS		3

#define X5_NOC_PORT_EMMC		12
#define X5_NOC_PORT_ENET		13
#define X5_NOC_PORT_SD			14
#define X5_NOC_PORT_SDIO		15
#define X5_NOC_PORT_USB2		17
#define X5_NOC_PORT_USB3		18
#define X5_NOC_PORT_QSPI		(32 + 6)

/* The PLL output, as offset and output, of each value of the generator mux */
static const struct {
	u16 offset;
	bool r_out;
} x5_gen_parents[] = {
	[1] = { 0x00, false },	/* CPU PLL P */
	[2] = { 0x00, true },	/* CPU PLL R */
	[3] = { 0x10, false },	/* SYS0 PLL P */
	[4] = { 0x10, true },	/* SYS0 PLL R */
	[5] = { 0x20, false },	/* SYS1 PLL P */
	[6] = { 0x20, true },	/* SYS1 PLL R */
	[7] = { 0x40, true },	/* PIXEL PLL R */
};

struct x5_clk_desc {
	u16 offset;
	u8 bit;		/* 0 for a generator, the enable bit + 1 for a gate */
	u8 noc_port;	/* 0 for none, register * 32 + bit + 1 otherwise */
	u8 parent;	/* the parent of a gate */
};

#define X5_GEN(_id, _n, ...)	\
	[_id] = { .offset = X5_HPS_GEN(_n), __VA_ARGS__ }
#define X5_GATE(_id, _bit, _parent, ...)	\
	[_id] = { .offset = X5_HSIO_GATE, .bit = (_bit) + 1, .parent = (_parent), __VA_ARGS__ }

static const struct x5_clk_desc x5_clks[] = {
	[X5_BT1120_PCLK] = {
		.offset = 0x98, .bit = 4 + 1, .parent = X5_TOP_APB_CLK,
	},
	X5_GEN(X5_BT1120_PIXEL_CLK, 0x25),
	X5_GEN(X5_BT1120_ACLK, 0x28, .noc_port = 27 + 1),
	X5_GEN(X5_TOP_APB_CLK, 0x05),
	X5_GEN(X5_HSIO_QSPI_BUS_CLK, 0x33, .noc_port = X5_NOC_PORT_QSPI + 1),
	X5_GEN(X5_HSIO_QSPI_CORE_CLK, 0x34),
	X5_GEN(X5_HSIO_ENET_AXI_CLK, 0x35, .noc_port = X5_NOC_PORT_ENET + 1),
	X5_GEN(X5_HSIO_ENET_RGMII_CLK, 0x36),
	X5_GEN(X5_HSIO_ENET_PTP_REF_CLK, 0x37),
	X5_GEN(X5_HSIO_ENET_REF_CLK, 0x38),
	X5_GEN(X5_HSIO_EMMC_AXI_CLK, 0x39),
	X5_GEN(X5_HSIO_EMMC_CCLK, 0x3a),
	X5_GEN(X5_HSIO_SD_AXI_CLK, 0x3b),
	X5_GEN(X5_HSIO_SD_CCLK, 0x3c),
	X5_GEN(X5_HSIO_SDIO_AXI_CLK, 0x3d),
	X5_GEN(X5_HSIO_SDIO_CCLK, 0x3e),
	X5_GEN(X5_HSIO_24M_CLK, 0x3f),
	X5_GEN(X5_HSIO_USB2_AXI_CLK, 0x40, .noc_port = X5_NOC_PORT_USB2 + 1),
	X5_GEN(X5_HSIO_USB3_AXI_CLK, 0x41, .noc_port = X5_NOC_PORT_USB3 + 1),
	X5_GATE(X5_HSIO_ENET_PCLK, 4, X5_TOP_APB_CLK),
	X5_GATE(X5_HSIO_EMMC_ACLK, 8, X5_HSIO_EMMC_AXI_CLK,
		.noc_port = X5_NOC_PORT_EMMC + 1),
	X5_GATE(X5_HSIO_EMMC_HCLK, 9, X5_TOP_APB_CLK),
	X5_GATE(X5_HSIO_EMMC_BCLK, 10, X5_HSIO_EMMC_AXI_CLK),
	X5_GATE(X5_HSIO_EMMC_TCLK, 12, X5_HSIO_24M_CLK),
	X5_GATE(X5_HSIO_SD_ACLK, 13, X5_HSIO_SD_AXI_CLK,
		.noc_port = X5_NOC_PORT_SD + 1),
	X5_GATE(X5_HSIO_SD_HCLK, 14, X5_TOP_APB_CLK),
	X5_GATE(X5_HSIO_SD_BCLK, 15, X5_HSIO_SD_AXI_CLK),
	X5_GATE(X5_HSIO_SD_TCLK, 17, X5_HSIO_24M_CLK),
	X5_GATE(X5_HSIO_SDIO_ACLK, 18, X5_HSIO_SDIO_AXI_CLK,
		.noc_port = X5_NOC_PORT_SDIO + 1),
	X5_GATE(X5_HSIO_SDIO_HCLK, 19, X5_TOP_APB_CLK),
	X5_GATE(X5_HSIO_SDIO_BCLK, 20, X5_HSIO_SDIO_AXI_CLK),
	X5_GATE(X5_HSIO_SDIO_TCLK, 22, X5_HSIO_24M_CLK),
	X5_GATE(X5_HSIO_USB2_PCLK, 24, X5_TOP_APB_CLK),
	X5_GATE(X5_HSIO_USB3_PCLK, 26, X5_TOP_APB_CLK),
	X5_GATE(X5_HSIO_USB2_REF_CLK, 27, X5_OSC),
	X5_GATE(X5_HSIO_USB3_REF_CLK, 28, X5_OSC),
	X5_GATE(X5_HSIO_USB3_SUSPEND_CLK, 29, X5_OSC),
	[X5_LSIO_I2C0_PCLK] = {
		.offset = X5_LSIO0_GATE, .bit = 22 + 1, .parent = X5_TOP_APB_CLK,
	},
};

struct x5_clk_priv {
	void __iomem *base;
	struct regmap *noc;
};

static const struct x5_clk_desc *x5_clk_desc(ulong id)
{
	if (id >= ARRAY_SIZE(x5_clks) || !x5_clks[id].offset)
		return NULL;

	return &x5_clks[id];
}

static u32 x5_pll_divvco(u32 val)
{
	switch (val) {
	case 0x0:
		return 2;
	case 0x8:
		return 4;
	case 0xc:
		return 8;
	case 0xd:
		return 16;
	case 0xe:
		return 32;
	case 0xf:
		return 64;
	default:
		return 0;
	}
}

static ulong x5_pll_rate(void __iomem *pll, bool r_out)
{
	u32 cfg = readl(pll + X5_PLL_CFG);
	u32 fbdiv = readl(pll + X5_PLL_FBDIV);
	u32 postdiv = readl(pll + X5_PLL_POSTDIV);
	u32 div;
	u64 rate;

	if (r_out) {
		div = x5_pll_divvco(FIELD_GET(X5_PLL_POSTDIV_R_DIVVCO, postdiv));
		div *= FIELD_GET(X5_PLL_POSTDIV_R_DIV, postdiv) + 1;
	} else {
		div = x5_pll_divvco(FIELD_GET(X5_PLL_POSTDIV_P_DIVVCO, postdiv));
		div *= FIELD_GET(X5_PLL_POSTDIV_P_DIV, postdiv) + 1;
	}

	if (!div)
		return 0;

	div *= FIELD_GET(X5_PLL_CFG_PREDIV, cfg) + 1;

	rate = (u64)X5_OSC_RATE * FIELD_GET(X5_PLL_FBDIV_FRAC, fbdiv);
	rate >>= X5_PLL_FRAC_BITS;
	rate += (u64)X5_OSC_RATE *
		(FIELD_GET(X5_PLL_FBDIV_MINT, fbdiv) + X5_PLL_MINT_OFFSET);

	return DIV_ROUND_CLOSEST_ULL(rate, div);
}

/* 24 MHz x 198 / 8 / 2 = 297 MHz. Never retune a live output. */
static int x5_display_pll_start(void __iomem *pll)
{
	u32 val;
	int ret;

	if (readl(pll + X5_PLL_POSTDIV) & X5_PLL_OUTPUTS)
		return (readl(pll + X5_PLL_POSTDIV) & BIT(22)) ? 0 : -EBUSY;

	writel(0x2838, pll + X5_PLL_CFG);
	writel(FIELD_PREP(X5_PLL_FBDIV_MINT, 198 - X5_PLL_MINT_OFFSET),
	       pll + X5_PLL_FBDIV);
	/* Integer mode, high VCO range. */
	writel(0x3030, pll + X5_PLL_CFG);
	writel(FIELD_PREP(X5_PLL_POSTDIV_P_DIVVCO, 0xc) |
	       FIELD_PREP(X5_PLL_POSTDIV_R_DIVVCO, 0xc) |
	       FIELD_PREP(X5_PLL_POSTDIV_P_DIV, 1) |
	       FIELD_PREP(X5_PLL_POSTDIV_R_DIV, 1) | 3, pll + X5_PLL_POSTDIV);
	setbits_le32(pll + X5_PLL_FBDIV, BIT(26));
	setbits_le32(pll + X5_PLL_CFG, 3);
	ret = readl_poll_timeout(pll + 0xc, val, val & BIT(0), 1000);
	if (!ret)
		setbits_le32(pll + X5_PLL_POSTDIV, BIT(22));

	return ret;
}

static ulong x5_gen_parent_rate(struct x5_clk_priv *priv, ulong id, u32 val)
{
	u32 mux = FIELD_GET(X5_GEN_MUX, val);

	if (!mux)
		return X5_OSC_RATE;

	if (id == X5_BT1120_PIXEL_CLK) {
		if (mux > 4)
			return 0;
		return x5_pll_rate(priv->base + (mux & 1 ? X5_DISP_PLL : 0x40), mux > 2);
	}

	return x5_pll_rate(priv->base + x5_gen_parents[mux].offset,
			   x5_gen_parents[mux].r_out);
}

static ulong x5_clk_id_rate(struct x5_clk_priv *priv, ulong id)
{
	const struct x5_clk_desc *desc;
	ulong rate;
	u32 val;

	if (id == X5_OSC)
		return X5_OSC_RATE;

	desc = x5_clk_desc(id);
	if (!desc)
		return -ENOENT;

	if (desc->bit)
		return x5_clk_id_rate(priv, desc->parent);

	val = readl(priv->base + desc->offset);
	rate = x5_gen_parent_rate(priv, id, val);

	return DIV_ROUND_CLOSEST(rate, (FIELD_GET(X5_GEN_PREDIV, val) + 1) *
				       (FIELD_GET(X5_GEN_POSTDIV, val) + 1));
}

static ulong x5_clk_get_rate(struct clk *clk)
{
	return x5_clk_id_rate(dev_get_priv(clk->dev), clk->id);
}

static ulong x5_clk_set_rate(struct clk *clk, ulong rate)
{
	struct x5_clk_priv *priv = dev_get_priv(clk->dev);
	const struct x5_clk_desc *desc = x5_clk_desc(clk->id);
	ulong parent_rate, best_diff = ULONG_MAX;
	u32 pre, best_pre = 1, best_post = 1;
	u32 val;
	int ret;

	if (!desc || desc->bit || !rate)
		return -EINVAL;

	if (clk->id == X5_BT1120_PIXEL_CLK) {
		ret = x5_display_pll_start(priv->base + X5_DISP_PLL);
		if (ret)
			return ret;
	}

	val = readl(priv->base + desc->offset);
	/* Select display PLL P for pixels and CPU PLL P for AXI. */
	if (clk->id == X5_BT1120_PIXEL_CLK || clk->id == X5_BT1120_ACLK)
		val = (val & ~X5_GEN_MUX) | FIELD_PREP(X5_GEN_MUX, 1);
	parent_rate = x5_gen_parent_rate(priv, clk->id, val);
	if (!parent_rate)
		return -EINVAL;

	for (pre = 1; pre <= X5_GEN_PREDIV_MAX; pre++) {
		u32 post = clamp_t(u64,
				   DIV_ROUND_CLOSEST_ULL(parent_rate, (u64)rate * pre),
				   1, X5_GEN_POSTDIV_MAX);
		ulong cur = DIV_ROUND_CLOSEST(parent_rate, pre * post);
		ulong diff = cur > rate ? cur - rate : rate - cur;

		if (diff < best_diff) {
			best_diff = diff;
			best_pre = pre;
			best_post = post;
		}
	}

	clrsetbits_le32(priv->base + desc->offset,
			X5_GEN_PREDIV | X5_GEN_POSTDIV | X5_GEN_MUX,
			(val & X5_GEN_MUX) |
			FIELD_PREP(X5_GEN_PREDIV, best_pre - 1) |
			FIELD_PREP(X5_GEN_POSTDIV, best_post - 1));

	return DIV_ROUND_CLOSEST(parent_rate, best_pre * best_post);
}

/*
 * The port of a bus master must not be connected to the NoC while its clock is
 * off: release it after the clock is enabled, idle it before it is disabled.
 */
static int x5_clk_noc_set_idle(struct x5_clk_priv *priv, u8 port, bool idle)
{
	u32 mask = BIT((port - 1) % 32);
	u32 reg = (port - 1) / 32;
	u32 val;
	int ret;

	ret = regmap_update_bits(priv->noc, X5_NOC_IDLE_REQ(reg), mask, idle ? mask : 0);
	if (ret)
		return ret;

	return regmap_read_poll_timeout(priv->noc, X5_NOC_IDLE_STATUS(reg), val,
					!!(val & mask) == idle, 1,
					X5_NOC_TIMEOUT_MS);
}

static u32 x5_clk_enable_bit(const struct x5_clk_desc *desc)
{
	return desc->bit ? BIT(desc->bit - 1) : X5_GEN_EN;
}

static int x5_clk_enable(struct clk *clk)
{
	struct x5_clk_priv *priv = dev_get_priv(clk->dev);
	const struct x5_clk_desc *desc = x5_clk_desc(clk->id);
	int ret;

	if (!desc)
		return -ENOENT;

	/* SD hosts share generators across gates. Leave the parents running. */
	if (desc->bit && desc->parent != X5_OSC && desc->parent != X5_TOP_APB_CLK) {
		const struct x5_clk_desc *parent = x5_clk_desc(desc->parent);

		if (!parent)
			return -ENOENT;
		setbits_le32(priv->base + parent->offset, X5_GEN_EN);
	}

	setbits_le32(priv->base + desc->offset, x5_clk_enable_bit(desc));

	if (clk->id == X5_BT1120_ACLK)
		clrbits_le32(priv->base + X5_MIX_RESET, X5_BT1120_BIT);

	if (!desc->noc_port)
		return 0;

	ret = x5_clk_noc_set_idle(priv, desc->noc_port, false);
	if (ret)
		clrbits_le32(priv->base + desc->offset, x5_clk_enable_bit(desc));

	return ret;
}

static int x5_clk_disable(struct clk *clk)
{
	struct x5_clk_priv *priv = dev_get_priv(clk->dev);
	const struct x5_clk_desc *desc = x5_clk_desc(clk->id);
	int ret;

	if (!desc)
		return -ENOENT;

	if (desc->noc_port) {
		ret = x5_clk_noc_set_idle(priv, desc->noc_port, true);
		if (ret) {
			x5_clk_noc_set_idle(priv, desc->noc_port, false);
			dev_warn(clk->dev, "NoC port %u is still busy\n",
				 desc->noc_port - 1);
			return ret;
		}
	}

	clrbits_le32(priv->base + desc->offset, x5_clk_enable_bit(desc));

	return 0;
}

static const struct clk_ops x5_clk_ops = {
	.get_rate = x5_clk_get_rate,
	.set_rate = x5_clk_set_rate,
	.enable = x5_clk_enable,
	.disable = x5_clk_disable,
};

static int x5_clk_probe(struct udevice *dev)
{
	struct x5_clk_priv *priv = dev_get_priv(dev);

	priv->base = dev_read_addr_ptr(dev);
	if (!priv->base)
		return -EINVAL;

	priv->noc = syscon_regmap_lookup_by_phandle(dev, "d-robotics,noc");
	if (IS_ERR(priv->noc))
		return PTR_ERR(priv->noc);

	return 0;
}

static const struct udevice_id x5_clk_ids[] = {
	{ .compatible = "d-robotics,x5-hps-crm" },
	{ /* sentinel */ }
};

U_BOOT_DRIVER(x5_clk) = {
	.name		= "x5_clk",
	.id		= UCLASS_CLK,
	.of_match	= x5_clk_ids,
	.probe		= x5_clk_probe,
	.priv_auto	= sizeof(struct x5_clk_priv),
	.ops		= &x5_clk_ops,
};

static ulong x5_dsp_get_rate(struct clk *clk)
{
	void __iomem *base = dev_read_addr_ptr(clk->dev);
	u32 val = readl(base + 0x820);
	ulong rate;

	rate = FIELD_GET(X5_GEN_MUX, val) ? x5_pll_rate(base, false) : X5_OSC_RATE;
	return DIV_ROUND_CLOSEST(rate, (FIELD_GET(X5_GEN_PREDIV, val) + 1) *
				       (FIELD_GET(X5_GEN_POSTDIV, val) + 1));
}

static int x5_dsp_enable(struct clk *clk)
{
	void __iomem *base = dev_read_addr_ptr(clk->dev);

	switch (clk->id) {
	case X5_DSP_I2C_PCLK:
		/* The transmitter on this bus also needs the GPIO bank. */
		setbits_le32(base + 0x10, BIT(21) | BIT(13));
		clrbits_le32(base + 0x14, BIT(19) | BIT(13));
		break;
	case X5_DSP_UART_CLK:
		setbits_le32(base + 0x10, BIT(14));
		break;
	case X5_DSP_APB_CLK:
		break;
	default:
		return -ENOENT;
	}

	return 0;
}

static const struct clk_ops x5_dsp_ops = {
	.get_rate = x5_dsp_get_rate,
	.enable = x5_dsp_enable,
};

static const struct udevice_id x5_dsp_ids[] = {
	{ .compatible = "d-robotics,x5-dsp-crm" },
	{ }
};

U_BOOT_DRIVER(x5_dsp_clk) = {
	.name = "x5_dsp_clk",
	.id = UCLASS_CLK,
	.of_match = x5_dsp_ids,
	.ops = &x5_dsp_ops,
};
