#include "decoder.h"

int ff_pcm_bytes(const FfPcm *pcm)
{
	if (pcm->channels < 1 || pcm->channels > 2 || pcm->frames <= 0)
		return AVERROR(EINVAL);
	return av_samples_get_buffer_size(NULL, pcm->channels, pcm->frames,
					  AV_SAMPLE_FMT_S16, 1);
}
