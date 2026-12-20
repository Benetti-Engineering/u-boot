.. SPDX-License-Identifier: GPL-2.0-or-later

D-Robotics RDK X5
=================

The RDK X5 is a board with the D-Robotics X5 (Sunrise 5) SoC:

* 8x Arm Cortex-A55
* 4 or 8 GB of LPDDR4
* microSD slot and 128 MB of SPI NAND
* Gigabit Ethernet, USB 3.0, HDMI, CAN FD, Wi-Fi and Bluetooth

U-Boot supports the console on UART0, the GPIOs, the microSD card, the Gigabit
Ethernet port, the USB 3.0 host ports behind the on-board hub, and the USB 2.0
Type-C port as a device (``ums``). It has no reset and pin control drivers for
the SoC yet, so the pads, the resets and the clocks it does not drive are used
as the previous stage set them.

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

    load ${devtype} ${devnum}:${distro_bootpart} ${kernel_addr_r} ${prefix}u-boot.bin
    booti ${kernel_addr_r} - ${fdtcontroladdr}

and make a script of it:

.. code-block:: bash

    tools/mkimage -A arm64 -T script -C none -d boot.cmd boot.scr

Copy ``boot.scr`` and ``u-boot.bin`` to the bootable FAT partition of the card.
U-Boot then looks for ``extlinux/extlinux.conf`` or an EFI application on the
same card. It does not run ``boot.scr``, which would start U-Boot again.
