// SPDX-License-Identifier: GPL-2.0+
/*
 * Bouffalo Lab BL808 boot image
 *
 * The BootROM reads a 352-byte header from the start of the SPI NOR flash. It
 * tells the ROM how to talk to the flash, which clocks to set up and which of
 * the CPUs to start. The code follows at a fixed offset from which the flash
 * is mapped for execution in place.
 *
 * Copyright (C) 2026 Giulio Benetti <giulio.benetti@benettiengineering.com>
 */

#include "imagetool.h"
#include <image.h>
#include <u-boot/crc.h>

#define BFLB_BOOT_MAGIC		0x504e4642	/* "BFNP" */
#define BFLB_FLASH_MAGIC	0x47464346	/* "FCFG" */
#define BFLB_CLK_MAGIC		0x47464350	/* "PCFG" */
#define BFLB_REVISION		1

/* The flash is mapped starting from this offset, which must be 4K aligned */
#define BFLB_IMAGE_OFFSET	0x1000
#define BFLB_XIP_BASE		0x58000000

#define BFLB_BOOT_NO_SEGMENT	(1 << 8)
#define BFLB_BOOT_CRC_IGNORE	(1 << 16)
#define BFLB_BOOT_HASH_IGNORE	(1 << 17)
#define BFLB_BOOT_POWER_ON_MM	(1 << 18)
#define BFLB_BOOT_EM_SEL(x)	((x) << 19)
#define BFLB_BOOT_CMDS_EN	(1 << 22)
#define BFLB_BOOT_WRAP_MODE(x)	((x) << 23)
#define BFLB_BOOT_WRAP_LEN(x)	((x) << 25)
#define BFLB_BOOT_ICACHE_INVAL	(1 << 29)
#define BFLB_BOOT_DCACHE_INVAL	(1 << 30)

struct bflb_flash_cfg {
	uint8_t io_mode;
	uint8_t cont_read_support;
	uint8_t clk_delay;
	uint8_t clk_invert;
	uint8_t reset_en_cmd;
	uint8_t reset_cmd;
	uint8_t reset_cont_read_cmd;
	uint8_t reset_cont_read_cmd_size;
	uint8_t jedec_id_cmd;
	uint8_t jedec_id_cmd_dmy_clk;
	uint8_t enter_4b_addr_cmd;
	uint8_t exit_4b_addr_cmd;
	uint8_t sector_size;		/* KiB */
	uint8_t mfg_id;
	uint16_t page_size;
	uint8_t chip_erase_cmd;
	uint8_t sector_erase_cmd;
	uint8_t blk32_erase_cmd;
	uint8_t blk64_erase_cmd;
	uint8_t write_enable_cmd;
	uint8_t page_prog_cmd;
	uint8_t qpage_prog_cmd;
	uint8_t qpage_prog_addr_mode;
	uint8_t fast_read_cmd;
	uint8_t fast_read_dmy_clk;
	uint8_t qpi_fast_read_cmd;
	uint8_t qpi_fast_read_dmy_clk;
	uint8_t fast_read_do_cmd;
	uint8_t fast_read_do_dmy_clk;
	uint8_t fast_read_dio_cmd;
	uint8_t fast_read_dio_dmy_clk;
	uint8_t fast_read_qo_cmd;
	uint8_t fast_read_qo_dmy_clk;
	uint8_t fast_read_qio_cmd;
	uint8_t fast_read_qio_dmy_clk;
	uint8_t qpi_fast_read_qio_cmd;
	uint8_t qpi_fast_read_qio_dmy_clk;
	uint8_t qpi_page_prog_cmd;
	uint8_t write_vreg_enable_cmd;
	uint8_t wel_reg_index;
	uint8_t qe_reg_index;
	uint8_t busy_reg_index;
	uint8_t wel_bit_pos;
	uint8_t qe_bit_pos;
	uint8_t busy_bit_pos;
	uint8_t wel_reg_write_len;
	uint8_t wel_reg_read_len;
	uint8_t qe_reg_write_len;
	uint8_t qe_reg_read_len;
	uint8_t release_power_down_cmd;
	uint8_t busy_reg_read_len;
	uint8_t read_reg_cmd[4];
	uint8_t write_reg_cmd[4];
	uint8_t enter_qpi_cmd;
	uint8_t exit_qpi_cmd;
	uint8_t cont_read_mode;
	uint8_t cont_read_exit;
	uint8_t burst_wrap_cmd;
	uint8_t burst_wrap_cmd_dmy_clk;
	uint8_t burst_wrap_data_mode;
	uint8_t burst_wrap_data;
	uint8_t de_burst_wrap_cmd;
	uint8_t de_burst_wrap_cmd_dmy_clk;
	uint8_t de_burst_wrap_data_mode;
	uint8_t de_burst_wrap_data;
	uint16_t sector_erase_time;	/* ms */
	uint16_t blk32_erase_time;	/* ms */
	uint16_t blk64_erase_time;	/* ms */
	uint16_t page_prog_time;	/* ms */
	uint16_t chip_erase_time;	/* ms */
	uint8_t power_down_delay;	/* us */
	uint8_t qe_data;
};

struct bflb_clk_cfg {
	uint8_t xtal_type;
	uint8_t mcu_clk;
	uint8_t mcu_clk_div;
	uint8_t mcu_bclk_div;
	uint8_t mcu_pbclk_div;
	uint8_t lp_div;
	uint8_t dsp_clk;
	uint8_t dsp_clk_div;
	uint8_t dsp_bclk_div;
	uint8_t dsp_pbclk;
	uint8_t dsp_pbclk_div;
	uint8_t emi_clk;
	uint8_t emi_clk_div;
	uint8_t flash_clk_type;
	uint8_t flash_clk_div;
	uint8_t wifipll_pu;
	uint8_t aupll_pu;
	uint8_t cpupll_pu;
	uint8_t mipipll_pu;
	uint8_t uhspll_pu;
};

struct bflb_cpu_cfg {
	uint8_t enable;
	uint8_t halt;
	uint8_t cache;
	uint8_t reserved;
	uint32_t cache_range_h;
	uint32_t cache_range_l;
	uint32_t image_offset;
	uint32_t boot_entry;
	uint32_t msp;
};

struct bflb_reg_patch {
	uint32_t addr;
	uint32_t val;
};

struct bflb_boot_header {
	uint32_t magic;
	uint32_t revision;

	uint32_t flash_magic;
	struct bflb_flash_cfg flash;
	uint32_t flash_crc32;

	uint32_t clk_magic;
	struct bflb_clk_cfg clk;
	uint32_t clk_crc32;

	uint32_t boot_cfg;
	uint32_t group_image_offset;
	uint32_t aes_region_len;
	uint32_t img_len;
	uint8_t hash[32];

	struct bflb_cpu_cfg cpu[3];

	uint32_t boot2_pt_table[2];
	uint32_t flash_cfg_table_addr;
	uint32_t flash_cfg_table_len;

	struct bflb_reg_patch patch_on_read[4];
	struct bflb_reg_patch patch_on_jump[4];

	uint32_t reserved[5];
	uint32_t crc32;
};

_Static_assert(sizeof(struct bflb_flash_cfg) == 84, "bad flash config size");
_Static_assert(sizeof(struct bflb_clk_cfg) == 20, "bad clock config size");
_Static_assert(sizeof(struct bflb_boot_header) == 352, "bad header size");

/*
 * Conservative settings that work with any JEDEC compatible flash having the
 * quad enable bit in bit 1 of status register 2: the ROM reads in quad output
 * mode, or falls back to what it knows about the detected JEDEC ID.
 */
static const struct bflb_flash_cfg bflb_flash_cfg = {
	.io_mode = 0x11,
	.clk_delay = 1,
	.clk_invert = 1,
	.reset_en_cmd = 0x66,
	.reset_cmd = 0x99,
	.reset_cont_read_cmd = 0xff,
	.reset_cont_read_cmd_size = 3,
	.jedec_id_cmd = 0x9f,
	.enter_4b_addr_cmd = 0xb7,
	.exit_4b_addr_cmd = 0xe9,
	.sector_size = 4,
	.chip_erase_cmd = 0xc7,
	.sector_erase_cmd = 0x20,
	.blk32_erase_cmd = 0x52,
	.blk64_erase_cmd = 0xd8,
	.write_enable_cmd = 0x06,
	.page_prog_cmd = 0x02,
	.qpage_prog_cmd = 0x32,
	.fast_read_cmd = 0x0b,
	.fast_read_dmy_clk = 1,
	.qpi_fast_read_cmd = 0x0b,
	.qpi_fast_read_dmy_clk = 1,
	.fast_read_do_cmd = 0x3b,
	.fast_read_do_dmy_clk = 1,
	.fast_read_dio_cmd = 0xbb,
	.fast_read_qo_cmd = 0x6b,
	.fast_read_qo_dmy_clk = 1,
	.fast_read_qio_cmd = 0xeb,
	.fast_read_qio_dmy_clk = 2,
	.qpi_fast_read_qio_cmd = 0xeb,
	.qpi_fast_read_qio_dmy_clk = 2,
	.qpi_page_prog_cmd = 0x02,
	.write_vreg_enable_cmd = 0x50,
	.qe_reg_index = 1,
	.wel_bit_pos = 1,
	.qe_bit_pos = 1,
	.wel_reg_write_len = 2,
	.wel_reg_read_len = 1,
	.qe_reg_write_len = 2,
	.qe_reg_read_len = 1,
	.release_power_down_cmd = 0xab,
	.busy_reg_read_len = 1,
	.read_reg_cmd = { 0x05, 0x35 },
	.write_reg_cmd = { 0x01, 0x01 },
	.enter_qpi_cmd = 0x38,
	.exit_qpi_cmd = 0xff,
	.cont_read_mode = 0x20,
	.cont_read_exit = 0xf0,
	.burst_wrap_cmd = 0x77,
	.burst_wrap_cmd_dmy_clk = 3,
	.burst_wrap_data_mode = 2,
	.burst_wrap_data = 0x40,
	.de_burst_wrap_cmd = 0x77,
	.de_burst_wrap_cmd_dmy_clk = 3,
	.de_burst_wrap_data_mode = 2,
	.de_burst_wrap_data = 0xf0,
	.power_down_delay = 20,
};

static const struct bflb_clk_cfg bflb_clk_cfg = {
	.xtal_type = 7,		/* detect */
	.mcu_clk = 4,		/* WIFIPLL 320 MHz */
	.mcu_pbclk_div = 3,
	.lp_div = 1,
	.dsp_clk = 3,		/* WIFIPLL 320 MHz */
	.dsp_bclk_div = 1,
	.dsp_pbclk = 2,		/* WIFIPLL 160 MHz */
	.emi_clk = 2,		/* WIFIPLL 320 MHz */
	.emi_clk_div = 1,
	.flash_clk_type = 1,	/* XTAL */
	.wifipll_pu = 1,
	.aupll_pu = 1,
	.cpupll_pu = 1,
	.mipipll_pu = 1,
	.uhspll_pu = 1,
};

static uint32_t bflb_header_crc(const struct bflb_boot_header *hdr)
{
	return crc32(0, (const void *)hdr,
		     offsetof(struct bflb_boot_header, crc32));
}

static int bflbimage_check_params(struct image_tool_params *params)
{
	return params->lflag || params->iflag || !params->dflag;
}

static int bflbimage_check_image_type(uint8_t type)
{
	return type == IH_TYPE_BFLBIMAGE ? EXIT_SUCCESS : EXIT_FAILURE;
}

static int bflbimage_verify_header(unsigned char *buf, int size,
				   struct image_tool_params *params)
{
	const struct bflb_boot_header *hdr = (const void *)buf;

	if (size < BFLB_IMAGE_OFFSET)
		return -1;

	if (le32_to_cpu(hdr->magic) != BFLB_BOOT_MAGIC ||
	    le32_to_cpu(hdr->flash_magic) != BFLB_FLASH_MAGIC ||
	    le32_to_cpu(hdr->clk_magic) != BFLB_CLK_MAGIC)
		return -1;

	if (le32_to_cpu(hdr->flash_crc32) !=
	    crc32(0, (const void *)&hdr->flash, sizeof(hdr->flash)) ||
	    le32_to_cpu(hdr->clk_crc32) !=
	    crc32(0, (const void *)&hdr->clk, sizeof(hdr->clk)) ||
	    le32_to_cpu(hdr->crc32) != bflb_header_crc(hdr))
		return -1;

	return 0;
}

static void bflbimage_print_header(const void *buf,
				   struct image_tool_params *params)
{
	const struct bflb_boot_header *hdr = buf;

	printf("Image Type:   Bouffalo Lab Boot Image\n");
	printf("Image Offset: 0x%x\n", le32_to_cpu(hdr->group_image_offset));
	printf("Image Size:   %u bytes\n", le32_to_cpu(hdr->img_len));
	printf("Entry Point:  0x%x\n", le32_to_cpu(hdr->cpu[0].boot_entry));
}

static void bflbimage_set_header(void *buf, struct stat *sbuf, int ifd,
				 struct image_tool_params *params)
{
	struct bflb_boot_header *hdr = buf;

	memset(hdr, 0, sizeof(*hdr));

	hdr->magic = cpu_to_le32(BFLB_BOOT_MAGIC);
	hdr->revision = cpu_to_le32(BFLB_REVISION);

	hdr->flash_magic = cpu_to_le32(BFLB_FLASH_MAGIC);
	hdr->flash = bflb_flash_cfg;
	hdr->flash.page_size = cpu_to_le16(0x100);
	hdr->flash.sector_erase_time = cpu_to_le16(300);
	hdr->flash.blk32_erase_time = cpu_to_le16(1200);
	hdr->flash.blk64_erase_time = cpu_to_le16(1200);
	hdr->flash.page_prog_time = cpu_to_le16(50);
	hdr->flash.chip_erase_time = cpu_to_le16(30000);
	hdr->flash_crc32 = cpu_to_le32(crc32(0, (const void *)&hdr->flash,
					     sizeof(hdr->flash)));

	hdr->clk_magic = cpu_to_le32(BFLB_CLK_MAGIC);
	hdr->clk = bflb_clk_cfg;
	hdr->clk_crc32 = cpu_to_le32(crc32(0, (const void *)&hdr->clk,
					   sizeof(hdr->clk)));

	/* The image is not covered by a checksum, as for the vendor images */
	hdr->boot_cfg = cpu_to_le32(BFLB_BOOT_NO_SEGMENT |
				    BFLB_BOOT_CRC_IGNORE |
				    BFLB_BOOT_HASH_IGNORE |
				    BFLB_BOOT_POWER_ON_MM |
				    BFLB_BOOT_EM_SEL(1) |
				    BFLB_BOOT_CMDS_EN |
				    BFLB_BOOT_WRAP_MODE(1) |
				    BFLB_BOOT_WRAP_LEN(9) |
				    BFLB_BOOT_ICACHE_INVAL |
				    BFLB_BOOT_DCACHE_INVAL);
	hdr->group_image_offset = cpu_to_le32(BFLB_IMAGE_OFFSET);
	hdr->img_len = cpu_to_le32(sbuf->st_size - BFLB_IMAGE_OFFSET);

	/* Only the M0 core is started by the ROM */
	hdr->cpu[0].enable = 1;
	hdr->cpu[0].boot_entry = cpu_to_le32(BFLB_XIP_BASE);

	/* Register writes that the vendor tools ask the ROM for, undocumented */
	hdr->patch_on_jump[0].addr = cpu_to_le32(0x20000320);
	hdr->patch_on_jump[0].val = 0;
	hdr->patch_on_jump[1].addr = cpu_to_le32(0x2000f038);
	hdr->patch_on_jump[1].val = cpu_to_le32(0x18000000);

	hdr->crc32 = cpu_to_le32(bflb_header_crc(hdr));
}

static uint8_t bflbimage_header[BFLB_IMAGE_OFFSET];

U_BOOT_IMAGE_TYPE(
	bflbimage,
	"Bouffalo Lab Boot Image",
	BFLB_IMAGE_OFFSET,
	bflbimage_header,
	bflbimage_check_params,
	bflbimage_verify_header,
	bflbimage_print_header,
	bflbimage_set_header,
	NULL,
	bflbimage_check_image_type,
	NULL,
	NULL
);
