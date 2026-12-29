// SPDX-License-Identifier: (GPL-2.0+ OR MIT)
/*
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include <clk-uclass.h>
#include <dm.h>
#include <clk/sunxi.h>
#include <linux/bitops.h>

#include <dt-bindings/clock/sun55i-t536-ccu.h>
#include <dt-bindings/reset/sun55i-t536-ccu.h>

static struct ccu_clk_gate t536_gates[] = {
	[CLK_APB1]		= GATE_DUMMY,

	[CLK_BUS_MMC0]		= GATE(0xd0c, BIT(0)),
	[CLK_BUS_MMC1]		= GATE(0xd1c, BIT(0)),
	[CLK_BUS_MMC2]		= GATE(0xd2c, BIT(0)),

	[CLK_BUS_UART0]		= GATE(0xe00, BIT(0)),
	[CLK_BUS_UART1]		= GATE(0xe04, BIT(0)),
	[CLK_BUS_UART2]		= GATE(0xe08, BIT(0)),
	[CLK_BUS_UART3]		= GATE(0xe0c, BIT(0)),
	[CLK_BUS_UART4]		= GATE(0xe10, BIT(0)),
	[CLK_BUS_UART5]		= GATE(0xe14, BIT(0)),
	[CLK_BUS_UART6]		= GATE(0xe18, BIT(0)),
	[CLK_BUS_UART7]		= GATE(0xe20, BIT(0)),
	[CLK_BUS_UART8]		= GATE(0xe24, BIT(0)),
	[CLK_BUS_UART9]		= GATE(0xe28, BIT(0)),
	[CLK_BUS_UART10]	= GATE(0xe2c, BIT(0)),
	[CLK_BUS_UART11]	= GATE(0xe30, BIT(0)),
	[CLK_BUS_UART12]	= GATE(0xe34, BIT(0)),
	[CLK_BUS_UART13]	= GATE(0xe38, BIT(0)),
	[CLK_BUS_UART14]	= GATE(0xe3c, BIT(0)),
};

static struct ccu_reset t536_resets[] = {
	[RST_BUS_SMHC0]		= RESET(0xd0c, BIT(16)),
	[RST_BUS_SMHC1]		= RESET(0xd1c, BIT(16)),
	[RST_BUS_SMHC2]		= RESET(0xd2c, BIT(16)),

	[RST_BUS_UART0]		= RESET(0xe00, BIT(16)),
	[RST_BUS_UART1]		= RESET(0xe04, BIT(16)),
	[RST_BUS_UART2]		= RESET(0xe08, BIT(16)),
	[RST_BUS_UART3]		= RESET(0xe0c, BIT(16)),
	[RST_BUS_UART4]		= RESET(0xe10, BIT(16)),
	[RST_BUS_UART5]		= RESET(0xe14, BIT(16)),
	[RST_BUS_UART6]		= RESET(0xe18, BIT(16)),
	[RST_BUS_UART7]		= RESET(0xe20, BIT(16)),
	[RST_BUS_UART8]		= RESET(0xe24, BIT(16)),
	[RST_BUS_UART9]		= RESET(0xe28, BIT(16)),
	[RST_BUS_UART10]	= RESET(0xe2c, BIT(16)),
	[RST_BUS_UART11]	= RESET(0xe30, BIT(16)),
	[RST_BUS_UART12]	= RESET(0xe34, BIT(16)),
	[RST_BUS_UART13]	= RESET(0xe38, BIT(16)),
	[RST_BUS_UART14]	= RESET(0xe3c, BIT(16)),
};

const struct ccu_desc t536_ccu_desc = {
	.gates	= t536_gates,
	.resets	= t536_resets,
	.num_gates = ARRAY_SIZE(t536_gates),
	.num_resets = ARRAY_SIZE(t536_resets),
};
