/*
 * The end of the sound bus on the side of the DSP. It sets itself up, so this
 * only says what it can do.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 and
 * only version 2 as published by the Free Software Foundation.
 */
#include <linux/platform_device.h>
#include <sound/core.h>
#include <sound/pcm.h>
#include <sound/soc.h>
#include "msm7kv2-pcm.h"

#define RIB_STREAM { \
	.channels_min	= USE_CHANNELS_MIN, \
	.channels_max	= USE_CHANNELS_MAX, \
	.rate_min	= USE_RATE_MIN, \
	.rate_max	= USE_RATE_MAX, \
	.rates		= SNDRV_PCM_RATE_8000_48000, \
	.formats	= SNDRV_PCM_FMTBIT_S16_LE, \
}
static struct snd_soc_dai_driver rib_dai = {
	.name		= "msm-cpu-dai",
	.playback	= RIB_STREAM,
	.capture	= RIB_STREAM,
};

static const struct snd_soc_component_driver rib_dai_component = {
	.name		= "msm-cpu-dai",
};

static int rib_dai_probe(struct platform_device *pdev)
{
	return devm_snd_soc_register_component(&pdev->dev, &rib_dai_component,
					       &rib_dai, 1);
}

static struct platform_driver rib_dai_driver = {
	.probe	= rib_dai_probe,
	.driver	= { .name = "msm-cpu-dai" },
};
builtin_platform_driver(rib_dai_driver);
