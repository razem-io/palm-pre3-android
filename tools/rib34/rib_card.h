/* Part of msm7x30.c: the Pre 3 has a WM8958 behind the DSP. */
#include <linux/slab.h>
#include <sound/pcm_params.h>
#include "../codecs/wm8994.h"

static struct snd_soc_card snd_soc_card_msm;

/* The chip takes its clock from the sound bus, which runs at the speed of the
 * opened route, whatever speed a program plays at. */
static int rib_codec_rate(struct snd_soc_dai *dai, int stream, int rate,
			  int channels)
{
	bool play = stream == SNDRV_PCM_STREAM_PLAYBACK;
	struct snd_pcm_substream sub = { .stream = stream };
	struct snd_pcm_hw_params *p;
	int fll = max(rate * 256, 4096000);
	int rc = snd_soc_dai_set_fmt(dai, SND_SOC_DAIFMT_CBS_CFS |
				SND_SOC_DAIFMT_I2S | SND_SOC_DAIFMT_NB_NF);

	if (!rc)
		rc = snd_soc_dai_set_pll(dai, play ? WM8994_FLL1 : WM8994_FLL2,
				WM8994_FLL_SRC_BCLK, rate * 32, fll);
	if (!rc)
		rc = snd_soc_dai_set_sysclk(dai, play ? WM8994_SYSCLK_FLL1 :
				WM8994_SYSCLK_FLL2, fll, 0);
	if (rc)
		return rc;
	p = kzalloc(sizeof(*p), GFP_KERNEL);
	if (!p)
		return -ENOMEM;
	snd_mask_set(hw_param_mask(p, SNDRV_PCM_HW_PARAM_FORMAT),
		     SNDRV_PCM_FORMAT_S16_LE);
	hw_param_interval(p, SNDRV_PCM_HW_PARAM_RATE)->min = rate;
	hw_param_interval(p, SNDRV_PCM_HW_PARAM_RATE)->max = rate;
	hw_param_interval(p, SNDRV_PCM_HW_PARAM_CHANNELS)->min = channels;
	hw_param_interval(p, SNDRV_PCM_HW_PARAM_CHANNELS)->max = channels;
	rc = dai->driver->ops->hw_params(&sub, p, dai);
	kfree(p);
	return rc;
}

static int rib_route_opened(struct msm_snddev_info *dev)
{
	int stream = dev->capability & SNDDEV_CAP_RX ?
		SNDRV_PCM_STREAM_PLAYBACK : SNDRV_PCM_STREAM_CAPTURE;
	struct snd_soc_pcm_runtime *rtd = &snd_soc_card_msm.rtd[stream];

	if (dev->copp_id || !snd_soc_card_msm.instantiated)
		return 0;
	return rib_codec_rate(rtd->codec_dai, stream, dev->set_sample_rate, 2);
}

static const struct snd_soc_dapm_widget rib_widgets[] = {
	SND_SOC_DAPM_HP("Headphone", NULL),
	SND_SOC_DAPM_MIC("Headset Mic", NULL),
	SND_SOC_DAPM_MIC("Internal Mic", NULL),
	SND_SOC_DAPM_SPK("Speaker", NULL),
};

static const struct snd_soc_dapm_route rib_paths[] = {
	{ "Headphone", NULL, "HPOUT1L" },
	{ "Headphone", NULL, "HPOUT1R" },
	{ "Speaker", NULL, "SPKOUTLP" },
	{ "Speaker", NULL, "SPKOUTLN" },
	{ "DMIC1DAT", NULL, "Internal Mic" },
	{ "DMIC1DAT", NULL, "MICBIAS1" },
	{ "IN1LN", NULL, "Headset Mic" },
	{ "IN1LP", NULL, "Headset Mic" },
};
