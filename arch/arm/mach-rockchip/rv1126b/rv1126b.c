// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright Contributors to the U-Boot project.

#define LOG_CATEGORY LOGC_ARCH

#include <adc.h>
#include <dm.h>
#include <asm/armv8/mmu.h>
#include <asm/arch-rockchip/bootrom.h>
#include <asm/arch-rockchip/cru_rv1126b.h>
#include <asm/arch-rockchip/hardware.h>

#define PERI_GRF_BASE			0x20110000
#define PERI_GRF_USB3DRD_CON1		0x3c

#define PMU_GRF_BASE			0x20130000
#define PMU_GRF_SOC_CON0		0x00
#define USB3PHY_CLAMP_EN		BIT(14)

#define SGRF_SYS_BASE			0x20220000
#define SGRF_SYS_OTP_CON		0x1c
#define OTP_SECURE			BIT(1)

#define PMU2_BASE			0x20838000
#define PMU2_PWR_GATE_SFTCON0		0x210
#define PD_NPU_DOWN			BIT(0)

#define PVTPLL_VI_BASE			0x21c60000
#define PVTPLL_VEPU_BASE		0x21f00000
#define PVTPLL_VCP_BASE			0x21fc0000
#define PVTPLL_GCK_CFG			0x20
#define PVTPLL_GCK_LEN			0x24

const char * const boot_devices[BROM_LAST_BOOTSOURCE + 1] = {
	[BROM_BOOTSOURCE_EMMC] = "/soc@20000000/mmc@21470000",
	[BROM_BOOTSOURCE_SD] = "/soc@20000000/mmc@21d60000",
};

static struct mm_region rv1126b_mem_map[] = {
	{
		/* Peripherals */
		.virt = 0x20000000UL,
		.phys = 0x20000000UL,
		.size = 0x02800000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		/* On-chip RAM */
		.virt = 0x3ff1e000UL,
		.phys = 0x3ff1e000UL,
		.size = 0x000e2000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_DEVICE_NGNRNE) |
			 PTE_BLOCK_NON_SHARE |
			 PTE_BLOCK_PXN | PTE_BLOCK_UXN
	}, {
		.virt = 0x40000000UL,
		.phys = 0x40000000UL,
		.size = 0xc0000000UL,
		.attrs = PTE_BLOCK_MEMTYPE(MT_NORMAL) |
			 PTE_BLOCK_INNER_SHARE
	}, {
		/* List terminator */
		0,
	}
};

struct mm_region *mem_map = rv1126b_mem_map;

void board_debug_uart_init(void)
{
}

static void rv1126b_pvtpll_init(ulong base, u32 length)
{
	writel(0x01ff0000 | length, base + PVTPLL_GCK_LEN);
	writel(0x00230023, base + PVTPLL_GCK_CFG);
}

int arch_cpu_init(void)
{
	if (!IS_ENABLED(CONFIG_XPL_BUILD))
		return 0;

	/*
	 * The secure state of the bus masters and slaves is set up by TF-A,
	 * apart from the access of the non-secure world to the OTP.
	 */
	rk_clrreg(SGRF_SYS_BASE + SGRF_SYS_OTP_CON, OTP_SECURE);

	/* Make sure that the NPU domain is powered, Linux does not do it */
	rk_clrreg(PMU2_BASE + PMU2_PWR_GATE_SFTCON0, PD_NPU_DOWN);

	/* Keep the unused USB3 PHY in reset, isolated from the controller */
	rk_setreg(PMU_GRF_BASE + PMU_GRF_SOC_CON0, USB3PHY_CLAMP_EN);
	rk_setreg(RV1126B_PERISOFTRST_CON(1), BIT(7));
	writel(0xffff1100, PERI_GRF_BASE + PERI_GRF_USB3DRD_CON1);

	/*
	 * Linux clocks the video input, encoder and image processing blocks
	 * from these oscillators and expects them to be running.
	 */
	rv1126b_pvtpll_init(PVTPLL_VI_BASE, 0x64);
	rv1126b_pvtpll_init(PVTPLL_VEPU_BASE, 0x58);
	rv1126b_pvtpll_init(PVTPLL_VCP_BASE, 0x08);

	return 0;
}

#define HP_TIMER_BASE			CONFIG_ROCKCHIP_STIMER_BASE
#define HP_CTRL_REG			0x04
#define TIMER_EN			BIT(0)
#define HP_LOAD_COUNT0_REG		0x14
#define HP_LOAD_COUNT1_REG		0x18

void rockchip_stimer_init(void)
{
	u32 reg;

	if (!IS_ENABLED(CONFIG_XPL_BUILD))
		return;

	reg = readl(HP_TIMER_BASE + HP_CTRL_REG);
	if (reg & TIMER_EN)
		return;

	asm volatile("msr cntfrq_el0, %x0" : : "r" (CONFIG_COUNTER_FREQUENCY));
	writel(0xffffffff, HP_TIMER_BASE + HP_LOAD_COUNT0_REG);
	writel(0xffffffff, HP_TIMER_BASE + HP_LOAD_COUNT1_REG);
	rk_setreg(HP_TIMER_BASE + HP_CTRL_REG, TIMER_EN);
}

#if CONFIG_IS_ENABLED(ADC)
#define DNL_KEY_CHANNEL			0
#define DNL_KEY_MAX_VAL			240

/* The key is on channel 0 of the first ADC, not on channel 1 as usual */
int rockchip_dnl_key_pressed(void)
{
	struct udevice *dev;
	unsigned int val;

	if (uclass_get_device_by_seq(UCLASS_ADC, 0, &dev) &&
	    uclass_first_device_err(UCLASS_ADC, &dev))
		return false;

	if (adc_channel_single_shot(dev->name, DNL_KEY_CHANNEL, &val))
		return false;

	return val <= DNL_KEY_MAX_VAL;
}
#endif
