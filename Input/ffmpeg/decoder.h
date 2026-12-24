#ifndef XMMS_FFMPEG_DECODER_H
#define XMMS_FFMPEG_DECODER_H

#include "input.h"

typedef struct FfDecoder FfDecoder;

typedef struct
{
	const gint16 *samples;
	const float *fsamples;
	int frames, channels, sample_rate;
	gint64 position_ms;
} FfPcm;

int ff_pcm_bytes(const FfPcm *pcm);


/* The decoder borrows exclusive access to the demuxer until close. */
int ff_decoder_open(AVFormatContext *format, int stream_index, FfCancel *cancel,
		    FfDecoder **out);

int ff_decoder_read(FfDecoder *decoder, FfPcm *pcm);
int ff_decoder_seek(FfDecoder *decoder, gint64 position_ms);
void ff_decoder_close(FfDecoder *decoder);

#endif
