// SPDX-License-Identifier: GPL-2.0+
/*
 * Bouffalo Lab BL808 UART driver
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <clk.h>
#include <dm.h>
#include <serial.h>
#include <asm/io.h>
#include <linux/bitfield.h>
#include <linux/bitops.h>
#include <linux/err.h>
#include <linux/kernel.h>

#define UART_TX_CONFIG			0x00
#define  UART_TX_CONFIG_STOP_BITS	GENMASK(12, 11)
#define  UART_TX_CONFIG_DATA_BITS	GENMASK(10, 8)
#define  UART_TX_CONFIG_FREE_RUN	BIT(2)
#define  UART_TX_CONFIG_EN		BIT(0)
#define UART_RX_CONFIG			0x04
#define  UART_RX_CONFIG_DATA_BITS	GENMASK(10, 8)
#define  UART_RX_CONFIG_EN		BIT(0)
#define UART_BIT_PERIOD			0x08
#define  UART_BIT_PERIOD_RX		GENMASK(31, 16)
#define  UART_BIT_PERIOD_TX		GENMASK(15, 0)
#define UART_INT_MASK			0x24
#define UART_STATUS			0x30
#define  UART_STATUS_TX_BUSY		BIT(0)
#define UART_FIFO_CONFIG_0		0x80
#define  UART_FIFO_CONFIG_0_RX_CLR	BIT(3)
#define  UART_FIFO_CONFIG_0_TX_CLR	BIT(2)
#define UART_FIFO_CONFIG_1		0x84
#define  UART_FIFO_CONFIG_1_RX_CNT	GENMASK(13, 8)
#define  UART_FIFO_CONFIG_1_TX_FREE	GENMASK(5, 0)
#define UART_FIFO_WDATA			0x88
#define UART_FIFO_RDATA			0x8c

#define UART_FIFO_SIZE			32

struct bl808_serial_priv {
	void __iomem *base;
	ulong clk_rate;
};

static void bl808_uart_wait_idle(void __iomem *base)
{
	/* If the transmitter is off then the FIFO never drains */
	if (!(readl(base + UART_TX_CONFIG) & UART_TX_CONFIG_EN))
		return;

	while (FIELD_GET(UART_FIFO_CONFIG_1_TX_FREE,
			 readl(base + UART_FIFO_CONFIG_1)) < UART_FIFO_SIZE)
		;
	while (readl(base + UART_STATUS) & UART_STATUS_TX_BUSY)
		;
}

static void bl808_uart_setup(void __iomem *base, ulong clk_rate, int baudrate)
{
	u32 period = DIV_ROUND_CLOSEST(clk_rate, baudrate) - 1;

	bl808_uart_wait_idle(base);

	writel(0, base + UART_TX_CONFIG);
	writel(0, base + UART_RX_CONFIG);

	/* Always polled */
	writel(~0, base + UART_INT_MASK);
	writel(FIELD_PREP(UART_BIT_PERIOD_RX, period) |
	       FIELD_PREP(UART_BIT_PERIOD_TX, period), base + UART_BIT_PERIOD);
	writel(UART_FIFO_CONFIG_0_RX_CLR | UART_FIFO_CONFIG_0_TX_CLR,
	       base + UART_FIFO_CONFIG_0);

	/* 8 data bits, 1 stop bit */
	writel(FIELD_PREP(UART_TX_CONFIG_STOP_BITS, 1) |
	       FIELD_PREP(UART_TX_CONFIG_DATA_BITS, 7) |
	       UART_TX_CONFIG_FREE_RUN | UART_TX_CONFIG_EN,
	       base + UART_TX_CONFIG);
	writel(FIELD_PREP(UART_RX_CONFIG_DATA_BITS, 7) | UART_RX_CONFIG_EN,
	       base + UART_RX_CONFIG);
}

static int bl808_uart_putc(void __iomem *base, const char ch)
{
	if (!(readl(base + UART_FIFO_CONFIG_1) & UART_FIFO_CONFIG_1_TX_FREE))
		return -EAGAIN;

	writeb(ch, base + UART_FIFO_WDATA);

	return 0;
}

static int bl808_serial_setbrg(struct udevice *dev, int baudrate)
{
	struct bl808_serial_priv *priv = dev_get_priv(dev);

	if (baudrate <= 0 || baudrate > priv->clk_rate)
		return -EINVAL;

	bl808_uart_setup(priv->base, priv->clk_rate, baudrate);

	return 0;
}

static int bl808_serial_putc(struct udevice *dev, const char ch)
{
	struct bl808_serial_priv *priv = dev_get_priv(dev);

	return bl808_uart_putc(priv->base, ch);
}

static int bl808_serial_getc(struct udevice *dev)
{
	struct bl808_serial_priv *priv = dev_get_priv(dev);

	if (!(readl(priv->base + UART_FIFO_CONFIG_1) &
	      UART_FIFO_CONFIG_1_RX_CNT))
		return -EAGAIN;

	return readb(priv->base + UART_FIFO_RDATA);
}

static int bl808_serial_pending(struct udevice *dev, bool input)
{
	struct bl808_serial_priv *priv = dev_get_priv(dev);
	u32 val = readl(priv->base + UART_FIFO_CONFIG_1);

	if (input)
		return FIELD_GET(UART_FIFO_CONFIG_1_RX_CNT, val);

	return UART_FIFO_SIZE - FIELD_GET(UART_FIFO_CONFIG_1_TX_FREE, val);
}

static const struct dm_serial_ops bl808_serial_ops = {
	.setbrg = bl808_serial_setbrg,
	.putc = bl808_serial_putc,
	.getc = bl808_serial_getc,
	.pending = bl808_serial_pending,
};

static int bl808_serial_probe(struct udevice *dev)
{
	struct bl808_serial_priv *priv = dev_get_priv(dev);
	struct clk clk;
	ulong rate;
	int ret;

	priv->base = dev_read_addr_ptr(dev);
	if (!priv->base)
		return -EINVAL;

	ret = clk_get_by_index(dev, 0, &clk);
	if (ret)
		return ret;

	ret = clk_enable(&clk);
	if (ret && ret != -ENOSYS)
		return ret;

	rate = clk_get_rate(&clk);
	if (!rate || IS_ERR_VALUE(rate))
		return -EINVAL;
	priv->clk_rate = rate;

	return 0;
}

static const struct udevice_id bl808_serial_ids[] = {
	{ .compatible = "bflb,bl808-uart" },
	{ }
};

U_BOOT_DRIVER(serial_bl808) = {
	.name = "serial_bl808",
	.id = UCLASS_SERIAL,
	.of_match = bl808_serial_ids,
	.priv_auto = sizeof(struct bl808_serial_priv),
	.probe = bl808_serial_probe,
	.ops = &bl808_serial_ops,
	.flags = DM_FLAG_PRE_RELOC,
};

#ifdef CONFIG_DEBUG_UART_BL808
static inline void _debug_uart_init(void)
{
	bl808_uart_setup((void __iomem *)CONFIG_VAL(DEBUG_UART_BASE),
			 CONFIG_DEBUG_UART_CLOCK, CONFIG_BAUDRATE);
}

static inline void _debug_uart_putc(int ch)
{
	while (bl808_uart_putc((void __iomem *)CONFIG_VAL(DEBUG_UART_BASE), ch))
		;
}

#include <debug_uart.h>
DEBUG_UART_FUNCS
#endif
