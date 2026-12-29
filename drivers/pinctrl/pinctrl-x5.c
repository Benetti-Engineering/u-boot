// SPDX-License-Identifier: GPL-2.0-only
/*
 * D-Robotics X5 pin controller driver
 *
 * Each pad has one byte for its electrical configuration, in one of two
 * layouts, and most of them a 2-bit function selector in another register:
 *
 *	 | 7            | 6         | 5                   | 4:1   | 0       |
 * -----+--------------+-----------+---------------------+-------+---------|
 * 1.8V | -            | pull en   | pull select, 1 = up | drive | schmitt |
 * dual | (1.8V select)| pull up   | pull down           | drive | schmitt |
 *
 * The IO voltage of the dual voltage pads is selected for a whole bank of pads,
 * either by bit 31 of one of the pad registers, or, for the high speed pads, by
 * a register of the always-on controller.
 *
 * The register blocks are shared with other drivers, through a syscon.
 */

#include <dm.h>
#include <dm/device_compat.h>
#include <dm/pinctrl.h>
#include <linux/bitops.h>
#include <linux/err.h>
#include <linux/kernel.h>
#include <regmap.h>
#include <syscon.h>

#define X5_PAD_PULL_HI			BIT(6)
#define X5_PAD_PULL_LO			BIT(5)
#define X5_PAD_PULL			(X5_PAD_PULL_HI | X5_PAD_PULL_LO)
#define X5_PAD_DRIVE_SHIFT		1
#define X5_PAD_DRIVE			GENMASK(4, 1)
#define X5_PAD_SCHMITT			BIT(0)

#define X5_MUX_MASK			GENMASK(1, 0)

/* IO voltage of the high speed pads, in the always-on controller */
#define X5_HSIO_MS			0x40
#define X5_HSIO_MS_SD			1
#define X5_HSIO_MS_SD_HOST		BIT(0)

#define X5_NO_REG			0xffff
#define X5_NO_GPIO			0xff

/* Values of the power-source property */
#define X5_POWER_SD_HOST		0
#define X5_POWER_1V8			1800
#define X5_POWER_3V3			3300

#define X5_NUM_DRIVE			16

enum x5_pad_type {
	X5_PAD_AON,
	X5_PAD_1V8,
	X5_PAD_DUAL,
};

struct x5_pin {
	const char *name;
	enum x5_pad_type type;
	u16 pad_reg;
	u16 mux_reg;
	u16 ms_reg;
	u8 pad_shift;
	u8 mux_shift;
	u8 ms_bit;
	u8 gpio_func;
};

struct x5_pinctrl_data {
	const struct x5_pin *pins;
	unsigned int npins;
	bool ms_in_aon;
};

struct x5_pinctrl_priv {
	struct regmap *regmap;
	struct regmap *ms_regmap;
	const struct x5_pinctrl_data *data;
};

/* The pins are numbered from 0 without holes, in table order */
#define X5_PIN(_num, _name, _type, _pad, _pad_shift, _mux, _mux_shift,	\
	       _ms, _ms_bit, _gpio)					\
	[_num] = {							\
		.name = _name,						\
		.type = _type,						\
		.pad_reg = _pad,					\
		.pad_shift = _pad_shift,				\
		.mux_reg = _mux,					\
		.mux_shift = _mux_shift,				\
		.ms_reg = _ms,						\
		.ms_bit = _ms_bit,					\
		.gpio_func = _gpio,					\
	}

static const struct x5_pin x5_aon_pins[] = {
	X5_PIN(0, "aon_gpio0_pin0", X5_PAD_AON, 0x00, 0, X5_NO_REG, 0, X5_NO_REG, 0, 0),
	X5_PIN(1, "aon_gpio0_pin1", X5_PAD_AON, 0x00, 8, X5_NO_REG, 0, X5_NO_REG, 0, 0),
	X5_PIN(2, "aon_gpio0_pin2", X5_PAD_AON, 0x00, 16, X5_NO_REG, 0, X5_NO_REG, 0, 0),
	X5_PIN(3, "aon_gpio0_pin3", X5_PAD_AON, 0x00, 24, X5_NO_REG, 0, X5_NO_REG, 0, 0),
	X5_PIN(4, "aon_gpio0_pin4", X5_PAD_AON, 0x04, 0, X5_NO_REG, 0, X5_NO_REG, 0, 0),
	X5_PIN(5, "aon_env_vdd", X5_PAD_AON, 0x08, 24, 0x08, 8, X5_NO_REG, 0, 1),
	X5_PIN(6, "aon_env_cnn0", X5_PAD_AON, 0x0c, 0, 0x08, 10, X5_NO_REG, 0, 1),
	X5_PIN(7, "aon_env_cnn1", X5_PAD_AON, 0x0c, 8, 0x08, 12, X5_NO_REG, 0, 1),
	X5_PIN(8, "aon_pmic_en", X5_PAD_AON, 0x08, 0, X5_NO_REG, 0, X5_NO_REG, 0, X5_NO_GPIO),
	X5_PIN(9, "aon_hw_resetn", X5_PAD_AON, 0x0c, 16, X5_NO_REG, 0, X5_NO_REG, 0, X5_NO_GPIO),
	X5_PIN(10, "aon_resetn_out", X5_PAD_AON, 0x10, 0, X5_NO_REG, 0, X5_NO_REG, 0, X5_NO_GPIO),
	X5_PIN(11, "aon_irq_out", X5_PAD_AON, 0x10, 16, X5_NO_REG, 0, X5_NO_REG, 0, X5_NO_GPIO),
	/* Pads of the DSP subsystem */
	X5_PIN(12, "dsp_i2c7_scl", X5_PAD_1V8, 0x1c, 0, 0x34, 2, X5_NO_REG, 0, 1),
	X5_PIN(13, "dsp_i2c7_sda", X5_PAD_1V8, 0x1c, 8, 0x34, 0, X5_NO_REG, 0, 1),
	X5_PIN(14, "dsp_uart0_rxd", X5_PAD_1V8, 0x1c, 16, 0x38, 10, X5_NO_REG, 0, 1),
	X5_PIN(15, "dsp_uart0_txd", X5_PAD_1V8, 0x1c, 24, 0x38, 12, X5_NO_REG, 0, 1),
	X5_PIN(16, "dsp_i2s0_mclk", X5_PAD_1V8, 0x28, 0, 0x34, 8, X5_NO_REG, 0, 1),
	X5_PIN(17, "dsp_i2s0_sclk", X5_PAD_1V8, 0x20, 8, 0x34, 10, X5_NO_REG, 0, 1),
	X5_PIN(18, "dsp_i2s0_ws", X5_PAD_1V8, 0x20, 16, 0x34, 12, X5_NO_REG, 0, 1),
	X5_PIN(19, "dsp_i2s0_di", X5_PAD_1V8, 0x20, 24, 0x34, 4, X5_NO_REG, 0, 1),
	X5_PIN(20, "dsp_i2s0_do", X5_PAD_1V8, 0x20, 0, 0x34, 6, X5_NO_REG, 0, 1),
	X5_PIN(21, "dsp_i2s1_mclk", X5_PAD_DUAL, 0x28, 8, 0x34, 18, 0x24, 31, 1),
	X5_PIN(22, "dsp_i2s1_sclk", X5_PAD_DUAL, 0x24, 8, 0x34, 20, 0x24, 31, 1),
	X5_PIN(23, "dsp_i2s1_ws", X5_PAD_DUAL, 0x24, 16, 0x34, 22, 0x24, 31, 1),
	X5_PIN(24, "dsp_i2s1_di", X5_PAD_DUAL, 0x24, 24, 0x34, 14, 0x24, 31, 1),
	X5_PIN(25, "dsp_i2s1_do", X5_PAD_DUAL, 0x24, 0, 0x34, 16, 0x24, 31, 1),
	X5_PIN(26, "dsp_pdm_cko", X5_PAD_1V8, 0x28, 16, 0x34, 24, X5_NO_REG, 0, 1),
	X5_PIN(27, "dsp_pdm_in0", X5_PAD_1V8, 0x2c, 0, 0x34, 26, X5_NO_REG, 0, 1),
	X5_PIN(28, "dsp_pdm_in1", X5_PAD_1V8, 0x2c, 8, 0x34, 28, X5_NO_REG, 0, 1),
	X5_PIN(29, "dsp_pdm_in2", X5_PAD_1V8, 0x2c, 16, 0x34, 30, X5_NO_REG, 0, 1),
	X5_PIN(30, "dsp_pdm_in3", X5_PAD_1V8, 0x2c, 24, 0x38, 0, X5_NO_REG, 0, 1),
	X5_PIN(31, "dsp_spi6_sclk", X5_PAD_1V8, 0x30, 0, 0x38, 6, X5_NO_REG, 0, 1),
	X5_PIN(32, "dsp_spi6_ssn", X5_PAD_1V8, 0x30, 8, 0x38, 8, X5_NO_REG, 0, 1),
	X5_PIN(33, "dsp_spi6_miso", X5_PAD_1V8, 0x30, 16, 0x38, 2, X5_NO_REG, 0, 1),
	X5_PIN(34, "dsp_spi6_mosi", X5_PAD_1V8, 0x30, 24, 0x38, 4, X5_NO_REG, 0, 1),
};

static const struct x5_pin x5_hsio_pins[] = {
	X5_PIN(0, "hsio_enet_mdc", X5_PAD_DUAL, 0x18, 24, 0x5c, 30, X5_HSIO_MS, 2, 2),
	X5_PIN(1, "hsio_enet_mdio", X5_PAD_DUAL, 0x18, 16, 0x5c, 28, X5_HSIO_MS, 2, 2),
	X5_PIN(2, "hsio_enet_txd_0", X5_PAD_DUAL, 0x20, 0, 0x5c, 26, X5_HSIO_MS, 2, 2),
	X5_PIN(3, "hsio_enet_txd_1", X5_PAD_DUAL, 0x20, 8, 0x5c, 24, X5_HSIO_MS, 2, 2),
	X5_PIN(4, "hsio_enet_txd_2", X5_PAD_DUAL, 0x20, 16, 0x5c, 22, X5_HSIO_MS, 2, 2),
	X5_PIN(5, "hsio_enet_txd_3", X5_PAD_DUAL, 0x20, 24, 0x5c, 20, X5_HSIO_MS, 2, 2),
	X5_PIN(6, "hsio_enet_txen", X5_PAD_DUAL, 0x24, 16, 0x5c, 18, X5_HSIO_MS, 2, 2),
	X5_PIN(7, "hsio_enet_tx_clk", X5_PAD_DUAL, 0x24, 8, 0x5c, 16, X5_HSIO_MS, 2, 2),
	X5_PIN(8, "hsio_enet_rx_clk", X5_PAD_DUAL, 0x18, 0, 0x5c, 14, X5_HSIO_MS, 2, 2),
	X5_PIN(9, "hsio_enet_rxd_0", X5_PAD_DUAL, 0x1c, 0, 0x5c, 12, X5_HSIO_MS, 2, 2),
	X5_PIN(10, "hsio_enet_rxd_1", X5_PAD_DUAL, 0x1c, 8, 0x5c, 10, X5_HSIO_MS, 2, 2),
	X5_PIN(11, "hsio_enet_rxd_2", X5_PAD_DUAL, 0x1c, 16, 0x5c, 8, X5_HSIO_MS, 2, 2),
	X5_PIN(12, "hsio_enet_rxd_3", X5_PAD_DUAL, 0x1c, 24, 0x5c, 6, X5_HSIO_MS, 2, 2),
	X5_PIN(13, "hsio_enet_rxdv", X5_PAD_DUAL, 0x24, 0, 0x5c, 4, X5_HSIO_MS, 2, 2),
	X5_PIN(14, "hsio_enet_phy_clk", X5_PAD_DUAL, 0x40, 0, 0x5c, 2, X5_HSIO_MS, 2, 2),
	X5_PIN(15, "hsio_sd_wp", X5_PAD_DUAL, 0x34, 0, 0x60, 24, X5_HSIO_MS, 1, 2),
	X5_PIN(16, "hsio_sd_clk", X5_PAD_DUAL, 0x34, 16, 0x60, 22, X5_HSIO_MS, 1, 2),
	X5_PIN(17, "hsio_sd_cmd", X5_PAD_DUAL, 0x34, 8, 0x60, 20, X5_HSIO_MS, 1, 2),
	X5_PIN(18, "hsio_sd_cdn", X5_PAD_DUAL, 0x34, 24, 0x60, 18, X5_HSIO_MS, 1, 2),
	X5_PIN(19, "hsio_sd_data0", X5_PAD_DUAL, 0x30, 0, 0x60, 16, X5_HSIO_MS, 1, 2),
	X5_PIN(20, "hsio_sd_data1", X5_PAD_DUAL, 0x30, 8, 0x60, 14, X5_HSIO_MS, 1, 2),
	X5_PIN(21, "hsio_sd_data2", X5_PAD_DUAL, 0x30, 16, 0x60, 12, X5_HSIO_MS, 1, 2),
	X5_PIN(22, "hsio_sd_data3", X5_PAD_DUAL, 0x30, 24, 0x60, 10, X5_HSIO_MS, 1, 2),
	X5_PIN(23, "hsio_sdio_wp", X5_PAD_DUAL, 0x3c, 0, 0x60, 8, X5_HSIO_MS, 1, 2),
	X5_PIN(24, "hsio_sdio_clk", X5_PAD_DUAL, 0x3c, 16, 0x58, 30, X5_HSIO_MS, 1, 2),
	X5_PIN(25, "hsio_sdio_cmd", X5_PAD_DUAL, 0x3c, 8, 0x58, 28, X5_HSIO_MS, 1, 2),
	X5_PIN(26, "hsio_sdio_cdn", X5_PAD_DUAL, 0x3c, 24, 0x58, 26, X5_HSIO_MS, 1, 2),
	X5_PIN(27, "hsio_sdio_data0", X5_PAD_DUAL, 0x38, 0, 0x5c, 0, X5_HSIO_MS, 1, 2),
	X5_PIN(28, "hsio_sdio_data1", X5_PAD_DUAL, 0x38, 8, 0x60, 30, X5_HSIO_MS, 1, 2),
	X5_PIN(29, "hsio_sdio_data2", X5_PAD_DUAL, 0x38, 16, 0x60, 28, X5_HSIO_MS, 1, 2),
	X5_PIN(30, "hsio_sdio_data3", X5_PAD_DUAL, 0x38, 24, 0x60, 26, X5_HSIO_MS, 1, 2),
	X5_PIN(31, "hsio_qspi_ssn0", X5_PAD_1V8, 0x2c, 8, 0x58, 24, X5_NO_REG, 0, 2),
	X5_PIN(32, "hsio_qspi_ssn1", X5_PAD_1V8, 0x2c, 16, 0x58, 22, X5_NO_REG, 0, 2),
	X5_PIN(33, "hsio_qspi_sclk", X5_PAD_1V8, 0x2c, 0, 0x58, 20, X5_NO_REG, 0, 2),
	X5_PIN(34, "hsio_qspi_data0", X5_PAD_1V8, 0x28, 0, 0x60, 6, X5_NO_REG, 0, 2),
	X5_PIN(35, "hsio_qspi_data1", X5_PAD_1V8, 0x28, 8, 0x60, 4, X5_NO_REG, 0, 2),
	X5_PIN(36, "hsio_qspi_data2", X5_PAD_1V8, 0x28, 16, 0x60, 2, X5_NO_REG, 0, 2),
	X5_PIN(37, "hsio_qspi_data3", X5_PAD_1V8, 0x28, 24, 0x60, 0, X5_NO_REG, 0, 2),
	X5_PIN(38, "hsio_emmc_clk", X5_PAD_DUAL, 0x54, 0, 0x58, 18, X5_HSIO_MS, 3, 2),
	X5_PIN(39, "hsio_emmc_cmd", X5_PAD_DUAL, 0x54, 16, 0x58, 16, X5_HSIO_MS, 3, 2),
	X5_PIN(40, "hsio_emmc_data0", X5_PAD_DUAL, 0x4c, 0, 0x58, 14, X5_HSIO_MS, 3, 2),
	X5_PIN(41, "hsio_emmc_data1", X5_PAD_DUAL, 0x4c, 8, 0x58, 12, X5_HSIO_MS, 3, 2),
	X5_PIN(42, "hsio_emmc_data2", X5_PAD_DUAL, 0x4c, 16, 0x58, 10, X5_HSIO_MS, 3, 2),
	X5_PIN(43, "hsio_emmc_data3", X5_PAD_DUAL, 0x4c, 24, 0x58, 8, X5_HSIO_MS, 3, 2),
	X5_PIN(44, "hsio_emmc_data4", X5_PAD_DUAL, 0x50, 0, 0x58, 6, X5_HSIO_MS, 3, 2),
	X5_PIN(45, "hsio_emmc_data5", X5_PAD_DUAL, 0x50, 8, 0x58, 4, X5_HSIO_MS, 3, 2),
	X5_PIN(46, "hsio_emmc_data6", X5_PAD_DUAL, 0x50, 16, 0x58, 2, X5_HSIO_MS, 3, 2),
	X5_PIN(47, "hsio_emmc_data7", X5_PAD_DUAL, 0x50, 24, 0x58, 0, X5_HSIO_MS, 3, 2),
	X5_PIN(48, "hsio_emmc_rstn", X5_PAD_DUAL, 0x54, 8, 0xb8, 0, X5_HSIO_MS, 3, 2),
};

static const struct x5_pin x5_lsio_pins[] = {
	X5_PIN(0, "lsio_uart7_rx", X5_PAD_DUAL, 0x1c, 0, 0x84, 4, 0x1c, 31, 2),
	X5_PIN(1, "lsio_uart7_tx", X5_PAD_DUAL, 0x1c, 8, 0x84, 6, 0x1c, 31, 2),
	X5_PIN(2, "lsio_uart7_cts", X5_PAD_DUAL, 0x1c, 24, 0x84, 8, 0x1c, 31, 2),
	X5_PIN(3, "lsio_uart7_rts", X5_PAD_DUAL, 0x1c, 16, 0x84, 10, 0x1c, 31, 2),
	X5_PIN(4, "lsio_uart1_rx", X5_PAD_DUAL, 0x18, 0, 0x84, 12, 0x18, 31, 2),
	X5_PIN(5, "lsio_uart1_tx", X5_PAD_DUAL, 0x18, 8, 0x84, 14, 0x18, 31, 2),
	X5_PIN(6, "lsio_uart1_cts", X5_PAD_DUAL, 0x18, 24, 0x84, 28, 0x18, 31, 2),
	X5_PIN(7, "lsio_uart1_rts", X5_PAD_DUAL, 0x18, 16, 0x84, 30, 0x18, 31, 2),
	X5_PIN(8, "lsio_uart2_rx", X5_PAD_DUAL, 0x38, 0, 0x84, 16, 0x38, 31, 2),
	X5_PIN(9, "lsio_uart2_tx", X5_PAD_DUAL, 0x38, 8, 0x84, 18, 0x38, 31, 2),
	X5_PIN(10, "lsio_uart3_rx", X5_PAD_DUAL, 0x3c, 0, 0x84, 20, 0x38, 31, 2),
	X5_PIN(11, "lsio_uart3_tx", X5_PAD_DUAL, 0x3c, 8, 0x84, 22, 0x38, 31, 2),
	X5_PIN(12, "lsio_uart4_rx", X5_PAD_DUAL, 0x40, 0, 0x84, 24, 0x38, 31, 2),
	X5_PIN(13, "lsio_uart4_tx", X5_PAD_DUAL, 0x40, 8, 0x84, 26, 0x38, 31, 2),
	X5_PIN(14, "lsio_spi0_sclk", X5_PAD_1V8, 0x34, 0, 0x7c, 0, X5_NO_REG, 0, 2),
	X5_PIN(15, "lsio_spi1_ssn_1", X5_PAD_1V8, 0x44, 0, 0x78, 0, X5_NO_REG, 0, 1),
	X5_PIN(16, "lsio_spi1_sclk", X5_PAD_1V8, 0x30, 0, 0x78, 2, X5_NO_REG, 0, 1),
	X5_PIN(17, "lsio_spi1_ssn", X5_PAD_1V8, 0x30, 8, 0x78, 4, X5_NO_REG, 0, 1),
	X5_PIN(18, "lsio_spi1_miso", X5_PAD_1V8, 0x30, 16, 0x78, 6, X5_NO_REG, 0, 1),
	X5_PIN(19, "lsio_spi1_mosi", X5_PAD_1V8, 0x30, 24, 0x78, 8, X5_NO_REG, 0, 1),
	X5_PIN(20, "lsio_spi2_sclk", X5_PAD_DUAL, 0x2c, 0, 0x7c, 16, 0x2c, 31, 1),
	X5_PIN(21, "lsio_spi2_ssn", X5_PAD_DUAL, 0x2c, 8, 0x7c, 18, 0x2c, 31, 1),
	X5_PIN(22, "lsio_spi2_miso", X5_PAD_DUAL, 0x2c, 16, 0x7c, 20, 0x2c, 31, 1),
	X5_PIN(23, "lsio_spi2_mosi", X5_PAD_DUAL, 0x2c, 24, 0x7c, 22, 0x2c, 31, 1),
	X5_PIN(24, "lsio_spi3_sclk", X5_PAD_1V8, 0x28, 0, 0x7c, 24, X5_NO_REG, 0, 1),
	X5_PIN(25, "lsio_spi3_ssn", X5_PAD_1V8, 0x28, 8, 0x7c, 26, X5_NO_REG, 0, 1),
	X5_PIN(26, "lsio_spi3_miso", X5_PAD_1V8, 0x28, 16, 0x7c, 28, X5_NO_REG, 0, 1),
	X5_PIN(27, "lsio_spi3_mosi", X5_PAD_1V8, 0x28, 24, 0x7c, 30, X5_NO_REG, 0, 1),
	X5_PIN(28, "lsio_spi4_sclk", X5_PAD_1V8, 0x24, 0, 0x80, 0, X5_NO_REG, 0, 1),
	X5_PIN(29, "lsio_spi4_ssn", X5_PAD_1V8, 0x24, 8, 0x80, 2, X5_NO_REG, 0, 1),
	X5_PIN(30, "lsio_spi4_miso", X5_PAD_1V8, 0x24, 16, 0x80, 4, X5_NO_REG, 0, 1),
	X5_PIN(31, "lsio_spi4_mosi", X5_PAD_1V8, 0x24, 24, 0x80, 6, X5_NO_REG, 0, 1),
	X5_PIN(32, "lsio_spi5_sclk", X5_PAD_1V8, 0x20, 0, 0x80, 8, X5_NO_REG, 0, 1),
	X5_PIN(33, "lsio_spi5_ssn", X5_PAD_1V8, 0x20, 8, 0x80, 10, X5_NO_REG, 0, 1),
	X5_PIN(34, "lsio_spi5_miso", X5_PAD_1V8, 0x20, 16, 0x80, 12, X5_NO_REG, 0, 1),
	X5_PIN(35, "lsio_spi5_mosi", X5_PAD_1V8, 0x20, 24, 0x80, 14, X5_NO_REG, 0, 1),
	X5_PIN(36, "lsio_spi0_ssn", X5_PAD_1V8, 0x34, 8, 0x7c, 2, X5_NO_REG, 0, 2),
	X5_PIN(37, "lsio_spi0_miso", X5_PAD_1V8, 0x34, 16, 0x7c, 4, X5_NO_REG, 0, 2),
	X5_PIN(38, "lsio_spi0_mosi", X5_PAD_1V8, 0x34, 24, 0x7c, 6, X5_NO_REG, 0, 2),
	X5_PIN(39, "lsio_i2c0_scl", X5_PAD_DUAL, 0x10, 8, 0x80, 16, 0x10, 31, 1),
	X5_PIN(40, "lsio_i2c0_sda", X5_PAD_DUAL, 0x10, 0, 0x80, 18, 0x10, 31, 1),
	X5_PIN(41, "lsio_i2c1_scl", X5_PAD_DUAL, 0x10, 24, 0x80, 20, 0x10, 31, 1),
	X5_PIN(42, "lsio_i2c1_sda", X5_PAD_DUAL, 0x10, 16, 0x80, 22, 0x10, 31, 1),
	X5_PIN(43, "lsio_i2c2_scl", X5_PAD_1V8, 0x0c, 8, 0x80, 24, X5_NO_REG, 0, 1),
	X5_PIN(44, "lsio_i2c2_sda", X5_PAD_1V8, 0x0c, 0, 0x80, 26, X5_NO_REG, 0, 1),
	X5_PIN(45, "lsio_i2c3_scl", X5_PAD_1V8, 0x08, 8, 0x80, 28, X5_NO_REG, 0, 1),
	X5_PIN(46, "lsio_i2c3_sda", X5_PAD_1V8, 0x08, 0, 0x80, 30, X5_NO_REG, 0, 1),
	X5_PIN(47, "lsio_i2c4_scl", X5_PAD_1V8, 0x08, 24, 0x84, 0, X5_NO_REG, 0, 1),
	X5_PIN(48, "lsio_i2c4_sda", X5_PAD_1V8, 0x08, 16, 0x84, 2, X5_NO_REG, 0, 1),
};

/* Typical output high current in mA */
static const u8 x5_drive_ma[][X5_NUM_DRIVE] = {
	[X5_PAD_AON]	= { 2, 5, 7, 10, 14, 16, 18, 20, 26, 27, 29, 30, 32, 33, 34, 35 },
	[X5_PAD_1V8]	= { 1, 1, 3, 4, 6, 7, 9, 10, 11, 13, 14, 16, 17, 18, 20, 21 },
	[X5_PAD_DUAL]	= { 6, 10, 13, 16, 19, 22, 25, 28, 32, 35, 38, 41, 44, 47, 51, 54 },
};

static const struct x5_pin *x5_get_pin(struct udevice *dev, unsigned int num)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);

	if (num >= priv->data->npins)
		return NULL;

	return &priv->data->pins[num];
}

static int x5_get_pins_count(struct udevice *dev)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);

	return priv->data->npins;
}

static const char *x5_get_pin_name(struct udevice *dev, unsigned int selector)
{
	const struct x5_pin *pin = x5_get_pin(dev, selector);

	return pin ? pin->name : NULL;
}

static int x5_get_pin_muxing(struct udevice *dev, unsigned int selector,
			     char *buf, int size)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);
	const struct x5_pin *pin = x5_get_pin(dev, selector);
	u32 mux = 0, pad;
	int ret;

	if (!pin)
		return -EINVAL;

	ret = regmap_read(priv->regmap, pin->pad_reg, &pad);
	if (ret)
		return ret;

	if (pin->mux_reg != X5_NO_REG) {
		ret = regmap_read(priv->regmap, pin->mux_reg, &mux);
		if (ret)
			return ret;
	}

	snprintf(buf, size, "function: %lu pad: 0x%02x",
		 (mux >> pin->mux_shift) & X5_MUX_MASK,
		 (pad >> pin->pad_shift) & 0x7f);

	return 0;
}

static int x5_pin_set_mux(struct udevice *dev, unsigned int num,
			  unsigned int func)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);
	const struct x5_pin *pin = x5_get_pin(dev, num);

	if (!pin || func > X5_MUX_MASK)
		return -EINVAL;

	/* Pads without a function selector have function 0 only */
	if (pin->mux_reg == X5_NO_REG)
		return func ? -EINVAL : 0;

	return regmap_update_bits(priv->regmap, pin->mux_reg,
				  X5_MUX_MASK << pin->mux_shift,
				  func << pin->mux_shift);
}

static int x5_pinmux_property_set(struct udevice *dev, u32 pinmux_group)
{
	unsigned int num = pinmux_group >> 16;
	int ret;

	ret = x5_pin_set_mux(dev, num, pinmux_group & 0xffff);
	if (ret) {
		dev_err(dev, "cannot set pin %u to function %u\n", num,
			pinmux_group & 0xffff);
		return ret;
	}

	return num;
}

static int x5_gpio_request_enable(struct udevice *dev, unsigned int selector)
{
	const struct x5_pin *pin = x5_get_pin(dev, selector);

	if (!pin || pin->gpio_func == X5_NO_GPIO)
		return -EINVAL;

	return x5_pin_set_mux(dev, selector, pin->gpio_func);
}

static int x5_pin_set_power_source(struct udevice *dev,
				   const struct x5_pin *pin, u32 source)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);
	bool sd = priv->data->ms_in_aon && pin->ms_bit == X5_HSIO_MS_SD;
	u32 mask, val;

	if (pin->ms_reg == X5_NO_REG)
		return source == X5_POWER_1V8 ? 0 : -EINVAL;

	mask = BIT(pin->ms_bit);

	switch (source) {
	case X5_POWER_1V8:
		val = mask;
		break;
	case X5_POWER_3V3:
		val = 0;
		break;
	case X5_POWER_SD_HOST:
		if (!sd)
			return -EINVAL;

		return regmap_update_bits(priv->ms_regmap, pin->ms_reg,
					  X5_HSIO_MS_SD_HOST,
					  X5_HSIO_MS_SD_HOST);
	default:
		return -EINVAL;
	}

	if (sd)
		mask |= X5_HSIO_MS_SD_HOST;

	return regmap_update_bits(priv->ms_regmap, pin->ms_reg, mask, val);
}

static u32 x5_pin_pull_bits(const struct x5_pin *pin, bool up)
{
	if (pin->type == X5_PAD_1V8)
		return up ? X5_PAD_PULL : X5_PAD_PULL_HI;

	return up ? X5_PAD_PULL_HI : X5_PAD_PULL_LO;
}

static const struct pinconf_param x5_pinconf_params[] = {
	{ "bias-disable", PIN_CONFIG_BIAS_DISABLE, 0 },
	{ "bias-pull-up", PIN_CONFIG_BIAS_PULL_UP, 1 },
	{ "bias-pull-down", PIN_CONFIG_BIAS_PULL_DOWN, 1 },
	{ "drive-strength", PIN_CONFIG_DRIVE_STRENGTH, 0 },
	{ "input-schmitt-enable", PIN_CONFIG_INPUT_SCHMITT_ENABLE, 1 },
	{ "input-schmitt-disable", PIN_CONFIG_INPUT_SCHMITT_ENABLE, 0 },
	{ "power-source", PIN_CONFIG_POWER_SOURCE, X5_POWER_1V8 },
};

static int x5_pinconf_set(struct udevice *dev, unsigned int num,
			  unsigned int param, unsigned int arg)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);
	const struct x5_pin *pin = x5_get_pin(dev, num);
	unsigned int drive;
	u32 mask, val = 0;

	if (!pin)
		return -EINVAL;

	switch (param) {
	case PIN_CONFIG_BIAS_DISABLE:
		mask = X5_PAD_PULL;
		break;
	case PIN_CONFIG_BIAS_PULL_UP:
		mask = X5_PAD_PULL;
		val = x5_pin_pull_bits(pin, true);
		break;
	case PIN_CONFIG_BIAS_PULL_DOWN:
		mask = X5_PAD_PULL;
		val = x5_pin_pull_bits(pin, false);
		break;
	case PIN_CONFIG_DRIVE_STRENGTH:
		/* Use the weakest setting which provides the current */
		for (drive = 0; drive < X5_NUM_DRIVE - 1; drive++)
			if (x5_drive_ma[pin->type][drive] >= arg)
				break;
		mask = X5_PAD_DRIVE;
		val = drive << X5_PAD_DRIVE_SHIFT;
		break;
	case PIN_CONFIG_INPUT_SCHMITT_ENABLE:
		mask = X5_PAD_SCHMITT;
		val = arg ? X5_PAD_SCHMITT : 0;
		break;
	case PIN_CONFIG_POWER_SOURCE:
		return x5_pin_set_power_source(dev, pin, arg);
	default:
		return -ENOTSUPP;
	}

	return regmap_update_bits(priv->regmap, pin->pad_reg,
				  mask << pin->pad_shift, val << pin->pad_shift);
}

static const struct pinctrl_ops x5_pinctrl_ops = {
	.get_pins_count = x5_get_pins_count,
	.get_pin_name = x5_get_pin_name,
	.get_pin_muxing = x5_get_pin_muxing,
	.pinmux_property_set = x5_pinmux_property_set,
	.gpio_request_enable = x5_gpio_request_enable,
	.pinconf_num_params = ARRAY_SIZE(x5_pinconf_params),
	.pinconf_params = x5_pinconf_params,
	.pinconf_set = x5_pinconf_set,
	.set_state = pinctrl_generic_set_state,
};

static int x5_pinctrl_probe(struct udevice *dev)
{
	struct x5_pinctrl_priv *priv = dev_get_priv(dev);

	priv->data = (const struct x5_pinctrl_data *)dev_get_driver_data(dev);

	priv->regmap = syscon_node_to_regmap(dev_ofnode(dev));
	if (IS_ERR(priv->regmap)) {
		dev_err(dev, "failed to get the registers\n");
		return PTR_ERR(priv->regmap);
	}

	if (priv->data->ms_in_aon)
		priv->ms_regmap = syscon_regmap_lookup_by_phandle(dev,
								  "d-robotics,aon-pinctrl");
	else
		priv->ms_regmap = priv->regmap;

	if (IS_ERR(priv->ms_regmap)) {
		dev_err(dev, "failed to get the IO voltage registers\n");
		return PTR_ERR(priv->ms_regmap);
	}

	return 0;
}

static const struct x5_pinctrl_data x5_aon_data = {
	.pins = x5_aon_pins,
	.npins = ARRAY_SIZE(x5_aon_pins),
};

static const struct x5_pinctrl_data x5_hsio_data = {
	.pins = x5_hsio_pins,
	.npins = ARRAY_SIZE(x5_hsio_pins),
	.ms_in_aon = true,
};

static const struct x5_pinctrl_data x5_lsio_data = {
	.pins = x5_lsio_pins,
	.npins = ARRAY_SIZE(x5_lsio_pins),
};

static const struct udevice_id x5_pinctrl_ids[] = {
	{ .compatible = "d-robotics,x5-aon-pinctrl", .data = (ulong)&x5_aon_data },
	{ .compatible = "d-robotics,x5-hsio-pinctrl", .data = (ulong)&x5_hsio_data },
	{ .compatible = "d-robotics,x5-lsio-pinctrl", .data = (ulong)&x5_lsio_data },
	{ /* sentinel */ }
};

U_BOOT_DRIVER(x5_pinctrl) = {
	.name = "x5_pinctrl",
	.id = UCLASS_PINCTRL,
	.of_match = x5_pinctrl_ids,
	.ops = &x5_pinctrl_ops,
	.probe = x5_pinctrl_probe,
	.priv_auto = sizeof(struct x5_pinctrl_priv),
	.flags = DM_FLAG_PRE_RELOC,
};
