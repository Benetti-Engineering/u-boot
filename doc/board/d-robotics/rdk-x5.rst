.. SPDX-License-Identifier: GPL-2.0-or-later

D-Robotics RDK X5
=================

The RDK X5 is a board with the D-Robotics X5 (Sunrise 5) SoC:

* 8x Arm Cortex-A55
* 4 or 8 GB of LPDDR4
* microSD slot and 128 MB of SPI NAND
* Gigabit Ethernet, USB 3.0, HDMI, CAN FD, Wi-Fi and Bluetooth

U-Boot supports the console on UART0, the GPIOs, I2C0, the microSD card,
the Gigabit Ethernet port, the USB 3.0 host ports behind the on-board hub,
and the USB 2.0 Type-C port as a device (``ums``). The I2C0 pads are set up
for 3.3 V operation at 100 kHz. Use ``i2c bus`` to list the buses.

The video console mirrors serial output over HDMI at 1280x720, 60 Hz.
The BT.1120 controller reads packed YUV from memory and supplies the
SiI9022 on I2C7. The mode is fixed, without EDID or audio. Input stays
on serial. DMA stops at handoff and Linux sets up the display again.

The SPI NAND is available through the ``mtd`` command. Its first 8.5 MiB hold
the vendor firmware, in a read-only partition named ``firmware``. Never erase or
write this area, including through the whole ``spi-nand0`` device, which has no
such protection: the board cannot start without this firmware.

The MAC address is random, as the board has no storage for one that U-Boot
reads.

Boot flow
---------

The boot ROM loads the vendor firmware (DDR initialization, TF-A BL31 and
OP-TEE) and the vendor U-Boot from the SPI NAND. Only binaries of this firmware
are available. The vendor U-Boot runs the ``boot.scr`` script which it finds on
the microSD card, and this script can start U-Boot without writing to the NAND.

Building
--------

.. code-block:: bash

    export CROSS_COMPILE=aarch64-linux-gnu-
    make rdk-x5_defconfig
    make

Starting from the microSD card
------------------------------

``u-boot.bin`` begins with the header of an arm64 Linux image, so that the
vendor U-Boot can start it with ``booti``. Write this to ``boot.cmd``:

.. code-block:: none

    if load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} ${prefix}u-boot.bin; then
        if load ${devtype} ${devnum}:${distro_bootpart} ${fdt_addr_r} ${prefix}x5-rdk-x5.dtb; then
            booti ${kernel_addr_r} - ${fdt_addr_r}
        fi
    fi

and make a script of it:

.. code-block:: bash

    tools/mkimage -A arm64 -T script -C none -d boot.cmd boot.scr

Copy ``boot.scr``, ``u-boot.bin`` and the Linux ``x5-rdk-x5.dtb`` to the
bootable FAT partition. Place the Linux boot menu at
``/rdk-x5/extlinux/extlinux.conf`` and use absolute paths for the kernel
and device tree. The factory bootloader checks ``/`` and ``/boot/`` for an
extlinux menu before running scripts. A menu in either location could
bypass the second U-Boot.
