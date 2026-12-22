#include "decoder.h"
#include <libavcodec/avcodec.h>
#include <libavutil/common.h>
#include <libswresample/swresample.h>

struct FfDecoder
{
	AVFormatContext *format;
	AVStream *stream;
	FfCancel *cancel;
	AVCodecContext *codec;
	AVPacket *packet;
	AVFrame *frame;
	SwrContext *swr;
	enum AVSampleFormat input_format;
	gint16 *samples;
	unsigned int capacity;
	int channels, rate;
	gboolean draining;
	gint64 origin, next_sample, target;
};

static const AVRational milliseconds = { 1, 1000 };

int ff_pcm_bytes(const FfPcm *pcm)
{
	if (pcm->channels < 1 || pcm->channels > 2 || pcm->frames <= 0)
		return AVERROR(EINVAL);
	return av_samples_get_buffer_size(NULL, pcm->channels, pcm->frames,
					  AV_SAMPLE_FMT_S16, 1);
}

void ff_decoder_close(FfDecoder *decoder)
{
	if (!decoder)
		return;
	av_free(decoder->samples);
	swr_free(&decoder->swr);
	av_frame_free(&decoder->frame);
	av_packet_free(&decoder->packet);
	avcodec_free_context(&decoder->codec);
	g_free(decoder);
}

int ff_decoder_open(AVFormatContext *format, int stream_index, FfCancel *cancel,
		    FfDecoder **out)
{
	FfDecoder *decoder;
	AVStream *stream;
	AVCodecParameters *params;
	const AVCodec *codec;
	int ret = AVERROR(ENOMEM);

	*out = NULL;
	if (ff_interrupted(cancel))
		return AVERROR_EXIT;
	if (!format || stream_index < 0 || (unsigned)stream_index >= format->nb_streams)
		return AVERROR(EINVAL);
	stream = format->streams[stream_index];
	params = stream->codecpar;
	if (params->codec_type != AVMEDIA_TYPE_AUDIO || params->sample_rate <= 0 ||
	    params->ch_layout.nb_channels < 1 || params->ch_layout.nb_channels > 2 ||
	    stream->time_base.num <= 0 || stream->time_base.den <= 0)
		return AVERROR(EINVAL);
	codec = avcodec_find_decoder(params->codec_id);
	if (!codec)
		return AVERROR_DECODER_NOT_FOUND;

	decoder = g_new0(FfDecoder, 1);
	decoder->format = format;
	decoder->stream = stream;
	decoder->cancel = cancel;
	decoder->channels = params->ch_layout.nb_channels;
	decoder->rate = params->sample_rate;
	decoder->origin = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
	decoder->packet = av_packet_alloc();
	decoder->frame = av_frame_alloc();
	decoder->codec = avcodec_alloc_context3(codec);
	if (!decoder->packet || !decoder->frame || !decoder->codec)
		goto fail;
	ret = avcodec_parameters_to_context(decoder->codec, params);
	if (ret < 0)
		goto fail;
	decoder->codec->pkt_timebase = stream->time_base;
	ret = avcodec_open2(decoder->codec, codec, NULL);
	if (ret < 0)
		goto fail;
	*out = decoder;
	return 0;

fail:
	ff_decoder_close(decoder);
	return ret;
}

static int ff_decoder_feed(FfDecoder *decoder)
{
	AVPacket *packet = decoder->packet;
	int ret;

	for (;;)
	{
		if (ff_interrupted(decoder->cancel))
			return AVERROR_EXIT;
		ret = av_read_frame(decoder->format, packet);
		if (ff_interrupted(decoder->cancel))
		{
			av_packet_unref(packet);
			return AVERROR_EXIT;
		}
		if (ret == AVERROR_EOF)
		{
			AVIOContext *io = decoder->format->pb;

			if (io && io->error < 0 && io->error != AVERROR_EOF)
				return io->error;
			decoder->draining = TRUE;
			return avcodec_send_packet(decoder->codec, NULL);
		}
		if (ret < 0)
			return ret;
		if (packet->stream_index == decoder->stream->index)
			break;
		av_packet_unref(packet);
	}

	ret = avcodec_send_packet(decoder->codec, packet);
	av_packet_unref(packet);
	return ret;
}

static int ff_decoder_convert(FfDecoder *decoder, FfPcm *pcm)
{
	AVFrame *frame = decoder->frame;
	const uint8_t *input[2] = { frame->extended_data[0], frame->extended_data[1] };
	uint8_t *output;
	int bytes = ff_pcm_bytes(pcm);
	int ret;

	if (bytes < 0)
		return bytes;
	av_fast_malloc(&decoder->samples, &decoder->capacity, bytes);
	if (!decoder->samples)
		return AVERROR(ENOMEM);
	pcm->samples = decoder->samples;

	/* ALAC stores high-depth samples left-aligned. Round before narrowing. */
	if (frame->format == AV_SAMPLE_FMT_S32P || frame->format == AV_SAMPLE_FMT_S32)
	{
		gboolean planar = frame->format == AV_SAMPLE_FMT_S32P;

		for (int i = 0; i < pcm->frames * pcm->channels; i++)
		{
			const gint32 *plane = (const gint32 *)input[planar ? i % pcm->channels : 0];
			gint64 sample = plane[planar ? i / pcm->channels : i];

			decoder->samples[i] = av_clip_int16((sample + 32768) >> 16);
		}
		return 0;
	}

	if (!decoder->swr || decoder->input_format != frame->format)
	{
		swr_free(&decoder->swr);
		ret = swr_alloc_set_opts2(&decoder->swr, &frame->ch_layout,
					  AV_SAMPLE_FMT_S16, pcm->sample_rate,
					  &frame->ch_layout, frame->format,
					  pcm->sample_rate, 0, NULL);
		if (ret < 0)
			return ret;
		ret = swr_init(decoder->swr);
		if (ret < 0)
		{
			swr_free(&decoder->swr);
			return ret;
		}
		decoder->input_format = frame->format;
	}
	output = (uint8_t *)decoder->samples;
	ret = swr_convert(decoder->swr, &output, pcm->frames, input, pcm->frames);
	if (ret < 0)
		return ret;
	/* Format conversion at equal rates has no resampling delay. */
	return ret == pcm->frames ? 0 : AVERROR_INVALIDDATA;
}

int ff_decoder_read(FfDecoder *decoder, FfPcm *pcm)
{
	AVFrame *frame = decoder->frame;
	AVStream *stream = decoder->stream;
	AVRational samples = { 1, decoder->rate };
	gint64 start;
	int skip, ret;

	*pcm = (FfPcm){ 0 };
	for (;;)
	{
		if (ff_interrupted(decoder->cancel))
			return AVERROR_EXIT;
		ret = avcodec_receive_frame(decoder->codec, frame);
		if (ret == AVERROR(EAGAIN) && !decoder->draining)
		{
			ret = ff_decoder_feed(decoder);
			if (ret < 0)
				return ret;
			continue;
		}
		if (ret < 0)
			return ret;
		if (frame->ch_layout.nb_channels != decoder->channels ||
		    frame->sample_rate != decoder->rate || frame->nb_samples <= 0)
			return AVERROR_INVALIDDATA;

		start = decoder->next_sample;
		if (frame->best_effort_timestamp != AV_NOPTS_VALUE)
			start = av_rescale_q(av_sat_sub64(frame->best_effort_timestamp,
							  decoder->origin),
					     stream->time_base, samples);
		decoder->next_sample = av_sat_add64(start, frame->nb_samples);
		if (decoder->next_sample > decoder->target)
			break;
	}

	skip = start < decoder->target ? decoder->target - start : 0;
	pcm->frames = frame->nb_samples;
	pcm->channels = decoder->channels;
	pcm->sample_rate = decoder->rate;
	ret = ff_decoder_convert(decoder, pcm);
	if (ret < 0)
		return ret;
	pcm->samples += skip * pcm->channels;
	pcm->frames -= skip;
	pcm->position_ms = av_rescale_q(start + skip, samples, milliseconds);
	return 0;
}

int ff_decoder_seek(FfDecoder *decoder, gint64 position_ms)
{
	AVStream *stream = decoder->stream;
	AVRational samples = { 1, decoder->rate };
	gint64 target, preroll, timestamp;
	int ret;

	if (ff_interrupted(decoder->cancel))
		return AVERROR_EXIT;
	if (position_ms < 0)
		return AVERROR(EINVAL);
	target = av_rescale_q(position_ms, milliseconds, samples);
	if (target < 0)
		return AVERROR(EINVAL);

	/* Decode overlap before the target, including the MP4 priming packet. */
	preroll = MAX(target - 2LL * decoder->codec->frame_size, 0);
	timestamp = av_sat_add64(decoder->origin,
				 av_rescale_q(preroll, samples, stream->time_base));
	if (!preroll)
	{
		const AVIndexEntry *first = avformat_index_get_entry(stream, 0);

		if (first && first->timestamp < timestamp)
			timestamp = first->timestamp;
	}
	ret = av_seek_frame(decoder->format, stream->index, timestamp, AVSEEK_FLAG_BACKWARD);
	if (ff_interrupted(decoder->cancel))
		return AVERROR_EXIT;
	if (ret < 0)
		return ret;
	avcodec_flush_buffers(decoder->codec);
	av_packet_unref(decoder->packet);
	av_frame_unref(decoder->frame);
	swr_free(&decoder->swr);
	decoder->draining = FALSE;
	decoder->next_sample = preroll;
	decoder->target = target;
	return 0;
}
