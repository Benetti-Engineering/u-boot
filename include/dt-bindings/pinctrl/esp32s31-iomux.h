/* SPDX-License-Identifier: (GPL-2.0 OR MIT) */
/*
 * Pin multiplexing of the Espressif ESP32-S31.
 *
 * A pinmux cell names a pad and the function it takes, with the same
 * encoding and function ids as the Linux binding. Only the functions the
 * U-Boot driver knows about are listed.
 */

#ifndef _DT_BINDINGS_PINCTRL_ESP32S31_IOMUX_H
#define _DT_BINDINGS_PINCTRL_ESP32S31_IOMUX_H

#define ESP_PINMUX_PIN_SHIFT		16
#define ESP_PINMUX(pin, func)		(((pin) << ESP_PINMUX_PIN_SHIFT) | (func))

/* SD/MMC slot 0, on the dedicated pads GPIO20 to GPIO25 */
#define ESP_FUNC_S31_SDMMC_ID		39

#endif /* _DT_BINDINGS_PINCTRL_ESP32S31_IOMUX_H */
