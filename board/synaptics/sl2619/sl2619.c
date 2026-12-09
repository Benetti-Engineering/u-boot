// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2026 Synaptics Incorporated
 */

#include <asm/io.h>
#include <asm-generic/int-ll64.h>
#include <dm/ofnode.h>
#include <env.h>
#include <linux/arm-smccc.h>
#include <linux/bitops.h>
#include <linux/errno.h>
#include <linux/ioport.h>
#include <linux/string.h>
#include <mach/soc.h>
#include <mmc.h>
#include <net-common.h>

/* UART Software Reset Register */
#define SYNA_UART_SRR		0x88
/* Reset bits */
#define SYNA_UART_RST		BIT(0)
#define SYNA_UART_RST_FIFO_RCVR	BIT(1)
#define SYNA_UART_RST_FIFO_XMIT	BIT(2)
#define SYNA_UART_RST_ALL	(SYNA_UART_RST | SYNA_UART_RST_FIFO_RCVR | \
				 SYNA_UART_RST_FIFO_XMIT)

#define SYNA_SIP_SMC64_BCM_CMD	       0xC2000003

#define SP_CMD_OTP_ACCESS              0x2000005

#define OTP_ACCESS_READ		0
#define OTP_ACCESS_WRITE	1

#define OTP_MAC_ADDRESS_0	577
#define OTP_MAC_ADDRESS_1	578

/*
 * ROM boot code leaves the UART console in a non default state,
 * reset it before probing the serial driver.
 */
static int reset_console(void)
{
	struct resource res;
	const char *str;
	ofnode node;
	int ret;

	str = ofnode_read_chosen_string("stdout-path");
	if (!str)
		return -ENOENT;

	if (str[0] == '/') {
		node = ofnode_path(str);
	} else {
		char alias[32]; /* max recommended length in DT */
		const char *p;
		int namelen;

		p = strchr(str, ':');
		namelen = p ? p - str : strlen(str);
		if (namelen >= sizeof(alias))
			return -ENAMETOOLONG;
		memcpy(alias, str, namelen);
		alias[namelen] = '\0';
		node = ofnode_get_aliases_node(alias);
	}

	if (!ofnode_valid(node))
		return -ENOENT;

	ret = ofnode_read_resource(node, 0, &res);
	if (ret)
		return ret;

	if (!ofnode_device_is_compatible(node, "syna,sl2610-uart"))
		return -ENODEV;

	writel(SYNA_UART_RST_ALL, (uintptr_t)(res.start + SYNA_UART_SRR));

	return 0;
}

int board_early_init_f(void)
{
	reset_console();

	return 0;
}

#ifdef CONFIG_ARM_SMCCC
static unsigned long syna_smc(u32 svc, u32 op, u32 data1, u32 data2)
{
	struct arm_smccc_res res;

	arm_smccc_smc(svc, op, data1, data2, 0, 0, 0, 0, &res);

	if (res.a0 || res.a1) {
		pr_err("%s: Failed to exec svc=%x op=%x in secure mode (err = %ld / %ld)\n",
		       __func__, svc, op, res.a0, res.a1);
		return 0;
	}

	return res.a2;
}
#else
static unsigned long syna_smc(u32 svc, u32 op, u32 data1, u32 data2)
{
	return 0;
}
#endif

static int otp_read_mac(u8 *enetaddr, unsigned int *len)
{
	int retval = -EINVAL;

	if (*len > 6)
		goto out;

	*len = 0;

	retval = syna_smc(SYNA_SIP_SMC64_BCM_CMD, SP_CMD_OTP_ACCESS,
			  OTP_ACCESS_READ, OTP_MAC_ADDRESS_1);

	if (!retval)
		goto out;

	enetaddr[*len++] = (retval & 0xff00) >> 8;
	enetaddr[*len++] = retval & 0xff;

	retval = syna_smc(SYNA_SIP_SMC64_BCM_CMD, SP_CMD_OTP_ACCESS,
			  OTP_ACCESS_READ, OTP_MAC_ADDRESS_0);

	if (!retval)
		goto out;

	enetaddr[*len++] = (retval & 0xff000000) >> 24;
	enetaddr[*len++] = (retval & 0xff0000) >> 16;
	enetaddr[*len++] = (retval & 0xff00) >> 8;
	enetaddr[*len++] = retval & 0xff;

	retval = 0;
out:
	return retval;
}

int misc_init_r(void)
{
	u8 mac_addr[ARP_HLEN + 1];
	unsigned int len = ARP_HLEN;

	if (!eth_env_get_enetaddr("ethaddr", mac_addr)) {
		if (!otp_read_mac(mac_addr, &len)) {
			mac_addr[len] = '\0';
			if (is_valid_ethaddr(mac_addr))
				eth_env_set_enetaddr("ethaddr", mac_addr);
		}
	}

	return 0;
}

static int mmc_get_boot(void)
{
	static int mmc_flash_dev = -1;
	u32 boot_source;
	struct resource res;
	ofnode node;
	u32 val;
	int ret;

	if (mmc_flash_dev != -1)
		return mmc_flash_dev;

	node = ofnode_by_compatible(ofnode_null(), "syna,sl2610-soc-syscon");
	if (!ofnode_valid(node))
		return -ENODEV;

	ret = ofnode_read_resource(node, 0, &res);
	if (ret)
		return ret;

	val = readl(res.start + BOOTSTRAP_REG);
	boot_source = field_get(BOOT_MODE_MASK, val);

	switch (boot_source) {
	case BOOT_MODE_SPI_SD: mmc_flash_dev = 1; break;
	case BOOT_MODE_EMMC: mmc_flash_dev = 0; break;
	}

	return mmc_flash_dev;
}

int mmc_get_env_dev(void)
{
	int mmc_env_dev = CONFIG_IS_ENABLED(ENV_IS_IN_MMC,
					    (CONFIG_ENV_MMC_DEVICE_INDEX),
					    (-1));
	if (mmc_env_dev < 0)
		mmc_env_dev = mmc_get_boot();

	return mmc_env_dev;
}
