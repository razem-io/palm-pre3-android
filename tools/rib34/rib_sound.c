/*
 * Palm/HP Pre 3 ("rib"): sound. The DSP sends to a Wolfson WM8958 instead of
 * Qualcomm's own codec. Values and routes from Palm's 2.6.32 board-rib.c and
 * snddev_data.c.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/delay.h>
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/platform_device.h>
#include <linux/regulator/machine.h>
#include <linux/regulator/fixed.h>
#include <linux/mfd/msm-adie-codec.h>
#include <linux/mfd/wm8994/pdata.h>
#include <mach/board.h>
#include <mach/msm_adsp.h>
#include <mach/qdsp5v2/audio_dev_ctl.h>
#include <mach/qdsp5v2/msm_lpa.h>
#include <mach/qdsp5v2/snddev_icodec.h>
#include "devices.h"

#define WM8958_LDO1	168
#define WM8958_LDO2	167

static struct wm8994_drc_cfg rib_drc[] = {
	{ .name = "Speaker", .regs = {0x0124, 0x0868, 0x0022, 0x0101, 0x02e8} },
};

static struct wm8994_pdata rib_wm8958 = {
	.gpio_defaults = {
		0xa141, 0xa000, 0xa100, 0xa100, 0xa101, 0xa100,
		0xa100, 0xa101, 0xa101, 0xa101, 0xa101,
	},
	/* Not connected, but this way the chip goes to sleep without a click. */
	.lineout1_diff	= 1,
	.lineout2_diff	= 1,
	.ldo_ena_always_driven = true,
	.num_drc_cfgs	= ARRAY_SIZE(rib_drc),
	.drc_cfgs	= rib_drc,
};

static struct i2c_board_info rib_codec[] __initdata = {
	{ I2C_BOARD_INFO("wm8958", 0x1a), .platform_data = &rib_wm8958 },
};

/* Nothing here can be switched by the kernel except the two LDO pins. */
static struct regulator_consumer_supply rib_codec_supplies[] = {
	REGULATOR_SUPPLY("DBVDD1", "4-001a"),
	REGULATOR_SUPPLY("DBVDD2", "4-001a"),
	REGULATOR_SUPPLY("DBVDD3", "4-001a"),
	REGULATOR_SUPPLY("DCVDD", "4-001a"),
	REGULATOR_SUPPLY("AVDD1", "4-001a"),
	REGULATOR_SUPPLY("AVDD2", "4-001a"),
	REGULATOR_SUPPLY("CPVDD", "4-001a"),
	REGULATOR_SUPPLY("SPKVDD1", "4-001a"),
	REGULATOR_SUPPLY("SPKVDD2", "4-001a"),
};

/* The routes of the DSP in Palm's order, programs count them. */
#define RX (SNDDEV_CAP_RX | SNDDEV_CAP_VOICE)
#define TX (SNDDEV_CAP_TX | SNDDEV_CAP_VOICE)
static struct snddev_icodec_data rib_routes[] = {
#define ROUTE(n, cap, acdb, channels, rate) { .name = n, .capability = cap, \
	.acdb_id = acdb, .channel_mode = channels, .default_sample_rate = rate }
	ROUTE("handset_rx", RX, 0x01, 1, 8000),
	ROUTE("handset_tx", TX, 0x02, 1, 8000),
	ROUTE("headset_mono_rx", RX, 0x04, 1, 8000),
	ROUTE("headset_mono_tx", TX, 0x03, 1, 8000),
	ROUTE("speaker_mono_rx", RX, 0x07, 1, 8000),
	ROUTE("speaker_stereo_tx", TX, 0x06, 2, 8000),
	ROUTE("tty_headset_mono_rx", RX | SNDDEV_CAP_TTY, 0x0d, 1, 8000),
	ROUTE("tty_headset_mono_tx", TX | SNDDEV_CAP_TTY, 0x0c, 1, 8000),
	ROUTE("handset_dual_mic_endfire_tx", TX, 0x2e, 2, 8000),
	ROUTE("handset_dual_mic_broadside_tx", TX, 0x2c, 2, 8000),
	ROUTE("speaker_dual_mic_endfire_tx", TX, 0x2d, 2, 8000),
	ROUTE("speaker_dual_mic_broadside_tx", TX, 0x2b, 2, 8000),
	ROUTE("handset_slider_closed_rx", RX, 0x300, 1, 8000),
	ROUTE("handset_dual_mic_slider_closed_tx", TX, 0x100, 2, 8000),
	ROUTE("speaker_mono_slider_closed_rx", RX, 0x310, 1, 8000),
	ROUTE("speaker_stereo_slider_closed_tx", TX, 0x110, 2, 8000),
	ROUTE("headset_no_mic_slider_open_tx", TX, 0x120, 2, 8000),
	ROUTE("headset_no_mic_slider_closed_tx", TX, 0x122, 2, 8000),
	ROUTE("media_headset_rx", RX, 0x60, 2, 48000),
	ROUTE("media_headset_tx", TX, 0x61, 1, 48000),
	ROUTE("media_headset_mic_rx", RX, 0x62, 2, 48000),
	ROUTE("media_headset_mic_tx", TX, 0x63, 1, 48000),
	ROUTE("media_back_speaker_rx", RX, 0x64, 2, 48000),
	ROUTE("media_back_speaker_tx", TX, 0x65, 1, 48000),
	ROUTE("media_handset_rx", RX, 0x66, 2, 48000),
	ROUTE("media_handset_tx", TX, 0x67, 1, 48000),
	ROUTE("vc_headset_rx", RX, 0x70, 2, 8000),
	ROUTE("vc_headset_tx", TX, 0x71, 1, 8000),
	ROUTE("vc_headset_mic_rx", RX, 0x72, 2, 8000),
	ROUTE("vc_headset_mic_tx", TX, 0x73, 1, 8000),
	ROUTE("vc_back_speaker_rx", RX, 0x74, 2, 8000),
	ROUTE("vc_back_speaker_tx", TX, 0x75, 1, 8000),
	ROUTE("vc_handset_rx", RX, 0x76, 2, 8000),
	ROUTE("vc_handset_tx", TX, 0x77, 1, 8000),
};

/* snddev_icodec.c also drives Qualcomm's codec, which is not here. */
int adie_codec_open(struct adie_codec_dev_profile *profile,
		    struct adie_codec_path **path) { *path = NULL; return 0; }
int adie_get_detected_codec_type(void) { return -ENODEV; }
int adie_codec_setpath(struct adie_codec_path *p, u32 f, u32 o) { return 0; }
int adie_codec_proceed_stage(struct adie_codec_path *p, u32 s) { return 0; }
int adie_codec_close(struct adie_codec_path *p) { return 0; }
u32 adie_codec_freq_supported(struct adie_codec_dev_profile *p, u32 f)
{
	return 0;
}
int adie_codec_enable_sidetone(struct adie_codec_path *p, u32 e) { return 0; }
int adie_codec_set_device_digital_volume(struct adie_codec_path *p, u32 n,
					 u32 v) { return 0; }
int adie_codec_set_device_analog_volume(struct adie_codec_path *p, u32 n,
					u32 v) { return 0; }

/* The second sound bus is not connected. */
int mi2s_config_clk_gpio(void) { return -ENODEV; }
int mi2s_unconfig_clk_gpio(void) { return 0; }
int mi2s_config_data_gpio(u32 d, u8 m) { return -ENODEV; }
int mi2s_unconfig_data_gpio(u32 d, u8 m) { return 0; }

#define MEM(n, a, b) { .name = n, .start = a, .end = b, .flags = IORESOURCE_MEM }
#define PIN(n, p) { .name = n, .start = p, .end = p, .flags = IORESOURCE_IO }
static struct resource rib_aictl_res[] = { MEM("aictl", 0xa5000100, 0xa5000100) };
static struct resource rib_mi2s_res[] = {
	MEM("hdmi", 0xac900000, 0xac900038),
	MEM("codec_rx", 0xac940040, 0xac940078),
	MEM("codec_tx", 0xac980080, 0xac9800b8),
};
static struct resource rib_lpa_res[] = { MEM("lpa", 0xa5000000, 0xa50000a0) };
static struct resource rib_aux_pcm_res[] = {
	MEM("aux_codec_reg_addr", 0xac9c00c0, 0xac9c00c8),
	PIN("aux_pcm_dout", 138), PIN("aux_pcm_din", 139),
	PIN("aux_pcm_syncout", 140), PIN("aux_pcm_clkin_a", 141),
};
static struct msm_lpa_platform_data rib_lpa = {
	.obuf_hlb_size	= 0x2BFF8,
	.dsp_proc_id	= 0,
	.app_proc_id	= 2,
	.nosb_config	= { .llb_max_addr = 0x3ff8 },
	.sb_config	= { .llb_max_addr = 0x37f8, .sb_min_addr = 0x3800,
			    .sb_max_addr = 0x3ff8 },
};

#define DEVICE(v, n, r, p) static struct platform_device v = { .name = n, \
	.num_resources = ARRAY_SIZE(r), .resource = r, .dev.platform_data = p }
DEVICE(rib_aictl_dev, "audio_interct", rib_aictl_res, NULL);
DEVICE(rib_mi2s_dev, "mi2s", rib_mi2s_res, NULL);
DEVICE(rib_lpa_dev, "lpa", rib_lpa_res, &rib_lpa);
DEVICE(rib_aux_pcm_dev, "msm_aux_pcm", rib_aux_pcm_res, NULL);

/* What each decoder of the DSP can play, the same in every MSM7x30 phone.
 * patch-sound takes it from board-semc_mogami.c. */
#include "rib_decoders.h"

static struct platform_device *rib_sound_devices[] __initdata = {
	&msm_adsp_device, &msm_device_adspdec, &rib_aictl_dev, &rib_mi2s_dev,
	&rib_lpa_dev, &rib_aux_pcm_dev,
	&asoc_msm_pcm, &asoc_msm_dai1,
};

void __init rib_sound_init(void)
{
	int i;

	gpio_tlmm_config(GPIO_CFG(WM8958_LDO1, 0, GPIO_CFG_OUTPUT,
			 GPIO_CFG_PULL_DOWN, GPIO_CFG_2MA), GPIO_CFG_ENABLE);
	gpio_tlmm_config(GPIO_CFG(WM8958_LDO2, 0, GPIO_CFG_OUTPUT,
			 GPIO_CFG_PULL_DOWN, GPIO_CFG_2MA), GPIO_CFG_ENABLE);
	if (gpio_request(WM8958_LDO1, "WM8958_LDO1") ||
	    gpio_request(WM8958_LDO2, "WM8958_LDO2"))
		pr_err("rib: sound pins are taken\n");
	gpio_direction_output(WM8958_LDO1, 1);
	gpio_direction_output(WM8958_LDO2, 1);
	msleep(50);
	regulator_register_fixed(0, rib_codec_supplies,
				 ARRAY_SIZE(rib_codec_supplies));
	i2c_register_board_info(4, rib_codec, ARRAY_SIZE(rib_codec));
	platform_add_devices(rib_sound_devices, ARRAY_SIZE(rib_sound_devices));
	for (i = 0; i < ARRAY_SIZE(rib_routes); i++)
		platform_device_register_data(NULL, "snddev_icodec", i,
				&rib_routes[i], sizeof(rib_routes[i]));
}
