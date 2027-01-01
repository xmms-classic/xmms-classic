#include "decoder.h"
#include <libavcodec/avcodec.h>
#include <libavutil/common.h>
#include <libavutil/intreadwrite.h>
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
	AVChannelLayout swr_layout;
	int swr_rate, swr_channels;
	gint16 *samples;
	float *fsamples;
	unsigned int capacity, fcapacity;
	int channels, rate;
	gboolean draining;
	gboolean float_output;
	gint64 origin, next_sample, target, end_sample;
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
	av_free(decoder->fsamples);
	av_channel_layout_uninit(&decoder->swr_layout);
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
	ff_log_init();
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
	/* MP3 keeps decoder output as float and trims gapless framing itself;
	 * other codecs stay on the S16 path their exactness tests expect. */
	decoder->float_output = params->codec_id == AV_CODEC_ID_MP3;
	decoder->origin = stream->start_time == AV_NOPTS_VALUE ? 0 : stream->start_time;
	/* WebM Opus reports the pre-skip as a negative start time in FFmpeg 6.1,
	 * but the decoder already trims it from the first frame. */
	if (params->codec_id == AV_CODEC_ID_OPUS && decoder->origin < 0 &&
	    params->initial_padding > 0 && stream->time_base.num > 0 &&
	    stream->time_base.den > 0)
	{
		gint64 pre_skip = av_rescale_q(
			params->initial_padding,
			(AVRational){ 1, decoder->rate }, stream->time_base);
		gint64 limit = av_sat_add64(pre_skip, 1);

		if (limit > 0 && decoder->origin >= -limit)
			decoder->origin = 0;
	}
	decoder->end_sample = -1;
	if (params->codec_id == AV_CODEC_ID_AAC &&
	    format->iformat == av_find_input_format("mov") &&
	    stream->duration > 0 && stream->time_base.num > 0 &&
	    stream->time_base.den > 0 &&
	    stream->time_base.num <= G_MAXINT64 / decoder->rate)
	{
		gint64 factor = (gint64) stream->time_base.num * decoder->rate;

		if (factor > 0 &&
		    stream->duration <= (G_MAXINT64 / 2) / factor)
		{
			gint64 end = av_rescale_q(stream->duration,
						  stream->time_base,
						  (AVRational){ 1, decoder->rate });

			if (end > 0)
				decoder->end_sample = end;
		}
	}
	decoder->packet = av_packet_alloc();
	decoder->frame = av_frame_alloc();
	decoder->codec = avcodec_alloc_context3(codec);
	if (!decoder->packet || !decoder->frame || !decoder->codec)
		goto fail;
	ret = avcodec_parameters_to_context(decoder->codec, params);
	if (ret < 0)
		goto fail;
	decoder->codec->pkt_timebase = stream->time_base;
	if (decoder->float_output)
		/* Keep skip-samples side data so priming and padding stay visible. */
		decoder->codec->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;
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

	/* Float codec output is interleaved as-is: quantization happens once,
	 * after effects, at the output boundary. */
	if (decoder->float_output && (frame->format == AV_SAMPLE_FMT_FLTP ||
				      frame->format == AV_SAMPLE_FMT_FLT))
	{
		int count = pcm->frames * pcm->channels;
		gboolean planar = frame->format == AV_SAMPLE_FMT_FLTP;

		av_fast_malloc(&decoder->fsamples, &decoder->fcapacity,
			       count * sizeof(float));
		if (!decoder->fsamples)
			return AVERROR(ENOMEM);
		pcm->samples = NULL;
		pcm->fsamples = decoder->fsamples;
		if (!planar)
		{
			memcpy(decoder->fsamples, input[0],
			       count * sizeof(float));
			return 0;
		}
		const float *plane[2] = { NULL, NULL };

		for (int c = 0; c < pcm->channels; c++)
			memcpy(&plane[c], &input[c], sizeof plane[c]);
		for (int i = 0; i < count; i++)
			decoder->fsamples[i] =
				plane[i % pcm->channels][i / pcm->channels];
		return 0;
	}
	if (bytes < 0)
		return bytes;
	av_fast_malloc(&decoder->samples, &decoder->capacity, bytes);
	if (!decoder->samples)
		return AVERROR(ENOMEM);
	pcm->samples = decoder->samples;

	/* Left-aligned high-depth samples need rounding before narrowing. */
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

	if (!decoder->swr || decoder->input_format != frame->format ||
	    decoder->swr_rate != frame->sample_rate ||
	    decoder->swr_channels != frame->ch_layout.nb_channels ||
	    av_channel_layout_compare(&decoder->swr_layout,
				      &frame->ch_layout) != 0)
	{
		swr_free(&decoder->swr);
		av_channel_layout_uninit(&decoder->swr_layout);
		ret = av_channel_layout_copy(&decoder->swr_layout,
					     &frame->ch_layout);
		if (ret < 0)
			return ret;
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
		decoder->swr_rate = frame->sample_rate;
		decoder->swr_channels = frame->ch_layout.nb_channels;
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
	gint64 start, skip64, trailing, tail;
	int skip, ret;

	*pcm = (FfPcm){ 0 };
	for (;;)
	{
		trailing = 0;
		tail = 0;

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
		int channels = frame->ch_layout.nb_channels;
		int rate = frame->sample_rate;

		if (channels < 1 || channels > 2 || rate <= 0 ||
		    frame->nb_samples <= 0)
			return AVERROR_INVALIDDATA;
		if (rate != decoder->rate)
		{
			decoder->next_sample = av_rescale(decoder->next_sample,
							  rate, decoder->rate);
			decoder->target = av_rescale(decoder->target, rate,
						     decoder->rate);
			if (decoder->end_sample >= 0)
				decoder->end_sample = av_rescale(
					decoder->end_sample, rate, decoder->rate);
			decoder->rate = rate;
		}
		decoder->channels = channels;
		samples = (AVRational){ 1, rate };

		gboolean at_start = decoder->target == 0 &&
			decoder->next_sample == 0;

		start = decoder->next_sample;
		if (frame->best_effort_timestamp != AV_NOPTS_VALUE)
			start = av_rescale_q(av_sat_sub64(frame->best_effort_timestamp,
							  decoder->origin),
					     stream->time_base, samples);
		gint64 frame_end = av_sat_add64(start, frame->nb_samples);

		decoder->next_sample = frame_end;
		if (decoder->end_sample >= 0 && start >= decoder->end_sample)
		{
			av_frame_unref(frame);
			continue;
		}
		if (decoder->next_sample <= decoder->target)
			continue;
		if (decoder->end_sample >= 0 && frame_end > decoder->end_sample)
			tail = MIN(frame_end - decoder->end_sample,
				   (gint64) frame->nb_samples);
		skip64 = start < decoder->target ?
			av_sat_sub64(decoder->target, start) : 0;
		/* A seek drops packet skip side data in some containers. */
		if (at_start && start < 0 && stream->codecpar->initial_padding > 0)
			skip64 = stream->codecpar->initial_padding;
		/* MP3 gapless framing: the demuxer places pts before priming and
		 * reports the padding that trails the stream duration. */
		AVFrameSideData *gapless =
			av_frame_get_side_data(frame, AV_FRAME_DATA_SKIP_SAMPLES);

		if (gapless && gapless->size >= 8)
			trailing = AV_RL32(gapless->data + 4);
		gint64 total = frame->nb_samples;

		if (skip64 >= total || trailing > total - skip64 ||
		    tail > total - skip64 - trailing)
		{
			av_frame_unref(frame);
			continue;
		}
		skip = (int) skip64;
		break;
	}

	pcm->frames = frame->nb_samples;
	pcm->channels = decoder->channels;
	pcm->sample_rate = decoder->rate;
	ret = ff_decoder_convert(decoder, pcm);
	if (ret < 0)
		return ret;
	if (pcm->samples)
		pcm->samples += (gsize) skip * pcm->channels;
	else
		pcm->fsamples += (gsize) skip * pcm->channels;
	pcm->frames -= skip;
	if (trailing)
		pcm->frames -= (int) MIN(trailing, (gint64) pcm->frames);
	if (tail)
		pcm->frames -= (int) MIN(tail, (gint64) pcm->frames);
	gint64 position_sample = av_sat_add64(start, skip);

	if (position_sample < decoder->target)
		position_sample = decoder->target;
	pcm->position_ms = av_rescale_q(position_sample, samples, milliseconds);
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
