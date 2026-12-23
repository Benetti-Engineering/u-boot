.. SPDX-License-Identifier: GPL-2.0+

TEKVOX TEK4 and TEK4PRO
=======================

The TEKVOX TEK4 is a networked AV controller based on the NXP i.MX6ULL SoC,
with 512 MiB of DDR3, an eMMC and a 10/100 Mbit/s Ethernet port.

The TEK4PRO adds a second Ethernet port, audio, relays and more serial ports.

Building
--------

.. code-block:: bash

   $ export CROSS_COMPILE=arm-linux-gnueabihf-
   $ make tekvox-tek4_defconfig       # or tekvox-tek4pro_defconfig
   $ make

This generates the ``u-boot-dtb.imx`` image.

Loading over USB
----------------

When the SoC boots in serial downloader mode, U-Boot can be loaded through the
USB OTG port with `uuu <https://github.com/nxp-imx/mfgtools>`_:

.. code-block:: bash

   $ uuu SDP: boot -f u-boot-dtb.imx

In this case U-Boot doesn't boot from the eMMC. It runs ``bootcmd_mfg``, which
starts fastboot so that the host can write the eMMC.
