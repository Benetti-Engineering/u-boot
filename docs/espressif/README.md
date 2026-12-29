# Espressif U-Boot Documentation

## Branch Strategy

### `integration/v2024.07-esp32s31` - Developer Preview

This branch is currently in **developer preview** and is **not yet recommended for production use**.

#### Purpose
- Quick access to ESP32-S31 support
- Technical validation and feedback collection
- Evaluation and testing purposes only

#### What to Expect
- **Limited chip support**: ESP32-S31 only
- **Irregular updates**: No scheduled release cadence
- **Breaking changes**: May occur without notice
- **Limited feature acceptance**: New feature requests may not be accepted during the Developer Preview
- **Bug fixes**: Bug fixes may be addressed on a best-effort basis during the Developer Preview

#### Maintenance Policy
- Bug reports are welcome but may be deferred
- Pull requests reviewed on a case-by-case basis
- No API/ABI compatibility guarantees
- Best-effort support only

#### Recommended For
- Early adopters wanting immediate ESP32-S31 access
- Hardware evaluation and prototyping
- Testing and providing feedback to Espressif

#### Not Recommended For
- Production deployments
- Long-term projects requiring stability
- Critical systems

## ESP32-S31-Korvo-1

The ESP32-S31-Korvo-1 has its own configuration,
`espressif_esp32s31_korvo_1_defconfig`, which shares the SPL and the board
code with the generic `espressif_esp32s31_defconfig` and adds the microSD
slot to U-Boot proper.

### microSD slot

The card is read in the SD default speed mode, 25 MHz with 4 data lines:

```
esp32s31> mmc dev 0
esp32s31> mmc info
esp32s31> ls mmc 0:1
esp32s31> load mmc 0:1 ${fit_addr_r} ${fitfile}
```

`fatload` and `ext4load` are available as well. Limits, which come from the
320 KiB of internal RAM U-Boot runs from:

- DOS partition tables only, no GPT,
- FAT and ext4 are read only, and FAT clusters can be 32 KiB at most,
- no `mmc write`,
- a command line can be 256 characters long.

### Boot order

`bootcmd` is `run sdboot; run norboot`:

1. `sdboot` loads the FIT named by `fitfile` (`fitImage`) from the first
   partition of the card to `fit_addr_r` (0x50800000) and boots its `conf-1`
   configuration with `bootargssd`, which takes the root file system from the
   second partition of the card. The kernel of the FIT has to be one which
   runs from RAM, and to fit in the 8 MiB below `fit_addr_r`.
   The images of the FIT have to be uncompressed and hashed with crc32, sha1
   or md5: gzip and sha256 are not built in, and a FIT which needs them is
   refused, after which `norboot` runs.
2. Without a card, or without that file, `norboot` boots from the flash as
   on the generic board.
