// SPDX-License-Identifier: GPL-2.0-or-later
/* D-Robotics X5 memory-fed BT.1120 console, CEA mode 4 (720p60). */

#include <clk.h>
#include <dm.h>
#include <i2c.h>
#include <mapmem.h>
#include <video.h>
#include <asm/cache.h>
#include <asm/gpio.h>
#include <asm/io.h>
#include <dm/uclass.h>
#include <linux/delay.h>
#include <linux/sizes.h>

#define WIDTH		1280
#define HEIGHT		720
#define PIXELS		(WIDTH * HEIGHT)
#define PIXEL_RATE	74250000
#define RANGE(a, b)	((a) | ((b) << 16))

struct x5_video {
	void __iomem *regs;
	u32 *scanout;
	struct gpio_desc reset;
};

/* The input endpoint is nested under ports/port@0 on the I2C transmitter. */
static int x5_hdmi_enable(struct udevice *dev)
{
	struct x5_video *priv = dev_get_priv(dev);
	ofnode port = dev_read_subnode(dev, "port");
	ofnode ep = ofnode_find_subnode(port, "endpoint");
	ofnode remote = ofnode_parse_phandle(ep, "remote-endpoint", 0);
	struct udevice *bus, *chip;
	ofnode node;
	int ret, i;
	/* TPI timing, 1x clock, YUV422 in, RGB out, swap input channels. */
	u8 video[] = { 0x01, 0x1d, 60, 0, 0, 5, 0xd0, 2, 0x60, 2, 0, 1 };
	u8 sync[] = { 0x80, 0, 110, 0, 0, 0, 40, 0, 5, 5 };
	u8 avi[14] = { 0, 0, 0x20, 0, 4 };

	if (!ofnode_valid(remote))
		return -ENODEV;
	node = ofnode_get_parent(ofnode_get_parent(ofnode_get_parent(remote)));
	if (!ofnode_device_is_compatible(node, "sil,sii9022"))
		return -ENODEV;

	ret = uclass_get_device_by_ofnode(UCLASS_I2C, ofnode_get_parent(node), &bus);
	if (ret)
		return ret;
	ret = i2c_get_chip(bus, ofnode_read_u32_default(node, "reg", 0x3b), 1, &chip);
	if (ret)
		return ret;
	ret = gpio_request_by_name_nodev(node, "reset-gpios", 0, &priv->reset,
					 GPIOD_IS_OUT | GPIOD_IS_OUT_ACTIVE);
	if (ret)
		return ret;
	mdelay(10);
	ret = dm_gpio_set_value(&priv->reset, 0);
	if (ret)
		return ret;
	mdelay(20);
	ret = dm_i2c_reg_write(chip, 0xc7, 0);
	if (ret)
		return ret;
	ret = dm_i2c_reg_read(chip, 0x1b);
	if (ret != 0xb0)
		return ret < 0 ? ret : -ENODEV;

	/* Keep TMDS muted until both timing and the AVI packet are valid. */
	ret = dm_i2c_reg_write(chip, 0x1a, 0x11);
	if (!ret)
		ret = dm_i2c_reg_write(chip, 0x1e, 0);
	if (!ret)
		ret = dm_i2c_write(chip, 0, video, sizeof(video));
	if (!ret)
		ret = dm_i2c_write(chip, 0x60, sync, sizeof(sync));
	avi[0] = 256 - (0x82 + 2 + 13);
	for (i = 1; i < sizeof(avi); i++)
		avi[0] -= avi[i];
	if (!ret)
		ret = dm_i2c_write(chip, 0x0c, avi, sizeof(avi));
	if (!ret)
		ret = dm_i2c_reg_write(chip, 0x63, 0x40);
	if (!ret)
		ret = dm_i2c_reg_write(chip, 0x1a, 1);

	return ret;
}

/* Limited-range BT.601. Each pair of pixels shares one chroma sample. */
static u32 x5_pack_pair(u32 a, u32 b)
{
	int r = (a >> 16) & 255, g = (a >> 8) & 255, bl = a & 255;
	int s = (b >> 16) & 255, t = (b >> 8) & 255, c = b & 255;
	u32 y0 = 16 + ((66 * r + 129 * g + 25 * bl + 128) >> 8);
	u32 y1 = 16 + ((66 * s + 129 * t + 25 * c + 128) >> 8);
	u32 u, v;

	r += s;
	g += t;
	bl += c;
	u = 128 + ((112 * bl - 38 * r - 74 * g + 256) >> 9);
	v = 128 + ((112 * r - 94 * g - 18 * bl + 256) >> 9);

	return y0 | (u << 8) | (y1 << 16) | (v << 24);
}

static int x5_sync(struct udevice *dev)
{
	struct video_priv *vid = dev_get_uclass_priv(dev);
	struct x5_video *priv = dev_get_priv(dev);
	int left = round_down(vid->damage.xstart, 2);
	int right = min(vid->damage.xend, WIDTH);
	int x, y;

	for (y = vid->damage.ystart; y < min(vid->damage.yend, HEIGHT); y++) {
		u32 *src = (u32 *)vid->fb + y * WIDTH;
		u32 *dst = priv->scanout + y * WIDTH / 2;

		for (x = left; x < right; x += 2)
			dst[x / 2] = x5_pack_pair(src[x], src[x + 1]);
		if (left < right)
			flush_dcache_range(round_down((ulong)&dst[left / 2], ARCH_DMA_MINALIGN),
					   ALIGN((ulong)&dst[(right + 1) / 2], ARCH_DMA_MINALIGN));
	}

	return 0;
}

static int x5_video_bind(struct udevice *dev)
{
	struct video_uc_plat *plat = dev_get_uclass_plat(dev);

	/* XRGB8888 console followed by the YUYV DMA buffer. */
	plat->size = PIXELS * 6;
	plat->align = SZ_64K;

	return 0;
}

static int x5_video_probe(struct udevice *dev)
{
	struct video_uc_plat *plat = dev_get_uclass_plat(dev);
	struct video_priv *vid = dev_get_uclass_priv(dev);
	struct x5_video *priv = dev_get_priv(dev);
	void __iomem *r = dev_read_addr_ptr(dev);
	void __iomem *route = dev_read_addr_index_ptr(dev, 1);
	phys_addr_t dma = plat->base + PIXELS * 4;
	struct clk_bulk clocks;
	struct clk pixel;
	ulong rate;
	int ret, i;

	if (!r || !route || !plat->base || dma + PIXELS * 2 > BIT_ULL(32))
		return -EINVAL;
	ret = clk_get_bulk(dev, &clocks);
	if (ret)
		return ret;
	ret = clk_get_by_name(dev, "pixel", &pixel);
	if (ret)
		return ret;
	rate = clk_set_rate(&pixel, PIXEL_RATE);
	if (rate != PIXEL_RATE)
		return -ERANGE;
	ret = clk_enable_bulk(&clocks);
	if (ret)
		return ret;

	priv->regs = r;
	writel(0, r);
	writel(0, r + 0x50);
	clrbits_le32(route, BIT(0));
	priv->scanout = map_sysmem(dma, PIXELS * 2);
	for (i = 0; i < PIXELS / 2; i++)
		priv->scanout[i] = 0x80108010;
	flush_dcache_range(dma, dma + PIXELS * 2);

	writel(10, r + 0x04); /* Burst length */
	writel(0, r + 0x08);
	writel(0, r + 0x0c);
	writel(dma, r + 0x10);
	writel(WIDTH, r + 0x18);
	writel(HEIGHT, r + 0x1c);
	writel(WIDTH / 4, r + 0x20); /* Stride in 64-bit words */
	writel(0, r + 0x24);
	writel(RANGE(1, 41), r + 0x28);
	writel(RANGE(1, 6), r + 0x2c);
	writel(1650, r + 0x30);
	writel(750, r + 0x34);
	writel(RANGE(221, 1500), r + 0x38);
	writel(RANGE(26, 745), r + 0x3c);
	writel(1, r + 0x40);
	writel(1, r + 0x44); /* Progressive */
	writel(0, r + 0x48);
	writel(BIT(1), r + 0x4c); /* Y first */
	writel(1, r);
	ret = x5_hdmi_enable(dev);
	if (ret) {
		writel(0, r);
		mdelay(40);
		clk_disable_bulk(&clocks);
		return ret;
	}

	vid->xsize = WIDTH;
	vid->ysize = HEIGHT;
	vid->bpix = VIDEO_BPP32;
	vid->format = VIDEO_X8R8G8B8;

	return 0;
}

static int x5_video_remove(struct udevice *dev)
{
	struct x5_video *priv = dev_get_priv(dev);

	/* Stop DMA before Linux can reuse the framebuffer pages. */
	writel(0, priv->regs);
	mdelay(40);

	return 0;
}

static const struct video_ops x5_video_ops = {
	.video_sync = x5_sync,
};

static const struct udevice_id x5_video_ids[] = {
	{ .compatible = "d-robotics,x5-bt1120" },
	{ }
};

U_BOOT_DRIVER(x5_video) = {
	.name = "x5_video",
	.id = UCLASS_VIDEO,
	.of_match = x5_video_ids,
	.bind = x5_video_bind,
	.probe = x5_video_probe,
	.remove = x5_video_remove,
	.priv_auto = sizeof(struct x5_video),
	.ops = &x5_video_ops,
	.flags = DM_FLAG_PRE_RELOC | DM_FLAG_OS_PREPARE,
};
