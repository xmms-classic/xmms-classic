#include "probe.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <libavcodec/avcodec.h>
#include <libavutil/intreadwrite.h>

const FfFormatPolicy *ff_policy_find_format(const FfPolicy *policy,
					    const AVInputFormat *format,
					    enum AVCodecID codec)
{
	if (!policy || !policy->formats || !format)
		return NULL;
	for (const FfFormatPolicy *entry = policy->formats; entry->demuxer; entry++)
		if (entry->codec == codec &&
		    format == av_find_input_format(entry->demuxer))
			return entry;
	return NULL;
}

gboolean ff_policy_accepts(const FfPolicy *policy, const AVInputFormat *format,
			   enum AVCodecID codec)
{
	if (policy && policy->formats)
		return ff_policy_find_format(policy, format, codec) != NULL;
	return policy && policy->accepts && format && policy->accepts(format, codec);
}

static gboolean clear_boxes(AVIOContext *io, gint64 end, unsigned depth,
			    gboolean *seen_moov, gboolean *seen_mdat)
{
	while (avio_tell(io) < end)
	{
		gint64 start = avio_tell(io);
		gint64 remain = end - start;
		gboolean trailing = depth == 0 && *seen_moov && *seen_mdat;
		gsize header = 8;
		guint64 size;
		guint32 type;

		if (remain < 8)
			return trailing;
		size = avio_rb32(io);
		type = avio_rb32(io);
		if (size == 1)
		{
			if (remain < 16)
				return trailing;
			size = ((guint64) avio_rb32(io) << 32) | avio_rb32(io);
			header = 16;
		}
		else if (size == 0)
			size = remain;
		if (avio_feof(io) || size < header || size > (guint64) remain)
			return trailing;
		gint64 next = start + size;

		if (depth == 0)
		{
			if (type == MKBETAG('m', 'o', 'o', 'v'))
				*seen_moov = TRUE;
			else if (type == MKBETAG('m', 'd', 'a', 't'))
				*seen_mdat = TRUE;
		}
		switch (type)
		{
		case MKBETAG('e', 'n', 'c', 'a'):
		case MKBETAG('d', 'r', 'm', 's'):
		case MKBETAG('p', 's', 's', 'h'):
		case MKBETAG('s', 'e', 'n', 'c'):
		case MKBETAG('s', 'i', 'n', 'f'):
			return FALSE;
		case MKBETAG('s', 't', 's', 'd'):
			if (avio_skip(io, 8) < 0 || avio_tell(io) > next)
				return FALSE;
			G_GNUC_FALLTHROUGH;
		case MKBETAG('m', 'o', 'o', 'v'):
		case MKBETAG('t', 'r', 'a', 'k'):
		case MKBETAG('m', 'd', 'i', 'a'):
		case MKBETAG('m', 'i', 'n', 'f'):
		case MKBETAG('s', 't', 'b', 'l'):
			if (depth >= 6 ||
			    !clear_boxes(io, next, depth + 1, seen_moov, seen_mdat))
				return FALSE;
			break;
		default:
			if (avio_seek(io, next, SEEK_SET) < 0)
				return FALSE;
		}
		if (avio_tell(io) > next ||
		    (avio_tell(io) < next && avio_seek(io, next, SEEK_SET) < 0))
			return FALSE;
	}
	return TRUE;
}

gboolean ff_validate_mp4_boxes(AVIOContext *io)
{
	gint64 end = avio_size(io);
	gboolean seen_moov = FALSE, seen_mdat = FALSE;

	if (end <= 0 || avio_seek(io, 0, SEEK_SET) != 0)
		return FALSE;
	if (!clear_boxes(io, end, 0, &seen_moov, &seen_mdat))
		return FALSE;
	return seen_moov && seen_mdat;
}

#define PROBE_LIMIT (256 * 1024)
#define IO_BUFFER 8192

typedef struct
{
	int fd;
	gint64 size, position, remaining;
	FfCancel *cancel;
} LocalFile;

static int local_read(void *opaque, uint8_t *buffer, int size)
{
	LocalFile *file = opaque;

	if (ff_interrupted(file->cancel))
		return AVERROR_EXIT;
	if (file->remaining == 0)
		return AVERROR_EOF;
	if (file->remaining > 0)
		size = MIN(size, file->remaining);
	ssize_t count = pread(file->fd, buffer, size, file->position);

	if (count < 0)
		return AVERROR(errno);
	file->position += count;
	if (file->remaining > 0)
		file->remaining -= count;
	return count ? count : AVERROR_EOF;
}

static int64_t local_seek(void *opaque, int64_t offset, int whence)
{
	LocalFile *file = opaque;
	int64_t target;

	if (whence == AVSEEK_SIZE)
		return file->size;
	whence &= ~AVSEEK_FORCE;
	switch (whence)
	{
	case SEEK_SET:
		target = offset;
		break;
	case SEEK_CUR:
		target = file->position + offset;
		break;
	case SEEK_END:
		target = file->size + offset;
		break;
	default:
		return AVERROR(EINVAL);
	}
	if (target < 0 || target > file->size)
		return AVERROR(EINVAL);
	file->position = target;
	return target;
}

static int deny_open(AVFormatContext *format, AVIOContext **io, const char *url,
		     int flags, AVDictionary **options)
{
	(void)format;
	(void)io;
	(void)url;
	(void)flags;
	(void)options;
	return AVERROR(EACCES);
}

static int local_open(const char *path, FfCancel *cancel, FfInput *input)
{
	struct stat st;
	int fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);

	if (fd < 0)
		return AVERROR(errno);
	if (fstat(fd, &st) || !S_ISREG(st.st_mode) || st.st_size <= 0) {
		close(fd);
		return AVERROR(EINVAL);
	}
	LocalFile *file = g_new0(LocalFile, 1);
	uint8_t *buffer = av_malloc(IO_BUFFER);

	file->fd = fd;
	file->size = st.st_size;
	file->remaining = PROBE_LIMIT;
	file->cancel = cancel;
	if (buffer)
		input->io = avio_alloc_context(buffer, IO_BUFFER, 0, file,
					       local_read, NULL, local_seek);
	if (!input->io) {
		av_free(buffer);
		close(fd);
		g_free(file);
		return AVERROR(ENOMEM);
	}
	return 0;
}

void ff_input_close(FfInput *input)
{
	if (!input)
		return;
	avformat_close_input(&input->format);
	if (input->io) {
		LocalFile *file = input->io->opaque;

		close(file->fd);
		g_free(file);
		av_freep(&input->io->buffer);
		avio_context_free(&input->io);
	}
	g_free(input->tags.artist);
	g_free(input->tags.title);
	g_free(input->tags.album);
	g_free(input->tags.date);
	g_free(input->tags.genre);
	g_free(input->tags.comment);
	g_free(input);
}

static int open_demuxer(FfInput *input, const AVInputFormat *format, const FfPolicy *policy)
{
	LocalFile *file = input->io->opaque;

	if (avio_seek(input->io, 0, SEEK_SET) < 0)
		return AVERROR_INVALIDDATA;
	AVFormatContext *ctx = avformat_alloc_context();

	if (!ctx)
		return AVERROR(ENOMEM);
	input->format = ctx;
	ctx->pb = input->io;
	ctx->flags |= AVFMT_FLAG_CUSTOM_IO;
	ctx->io_open = deny_open;
	ctx->interrupt_callback = (AVIOInterruptCB){ ff_interrupted, file->cancel };
	const char *whitelist = policy->demuxers ? policy->demuxers : format->name;

	if (!whitelist)
		return AVERROR(EINVAL);
	ctx->format_whitelist = av_strdup(whitelist);
	if (!ctx->format_whitelist)
		return AVERROR(ENOMEM);
	int ret = avformat_open_input(&input->format, NULL, format, NULL);

	if (ret < 0)
		return ret;
	input->stream_index = -1;
	for (unsigned i = 0; i < ctx->nb_streams; i++) {
		AVStream *stream = ctx->streams[i];
		AVCodecParameters *par = stream->codecpar;

		if (par->codec_type == AVMEDIA_TYPE_VIDEO &&
		    !(stream->disposition & AV_DISPOSITION_ATTACHED_PIC))
			return AVERROR_INVALIDDATA;
		if (par->codec_type != AVMEDIA_TYPE_AUDIO)
			continue;
		const FfFormatPolicy *format_policy =
			ff_policy_find_format(policy, ctx->iformat, par->codec_id);
		int max_channels = format_policy ? format_policy->max_channels : 2;

		if (!ff_policy_accepts(policy, ctx->iformat, par->codec_id) ||
		    (!policy->metadata_only &&
		     par->ch_layout.nb_channels > max_channels))
			continue;
		if (input->stream_index < 0)
			input->stream_index = i;
	}
	return input->stream_index < 0 ? AVERROR_STREAM_NOT_FOUND : 0;
}

static int check_audio(FfInput *input, const FfPolicy *policy)
{
	AVFormatContext *ctx = input->format;
	AVCodecParameters *par = ctx->streams[input->stream_index]->codecpar;
	const FfFormatPolicy *format_policy =
		ff_policy_find_format(policy, ctx->iformat, par->codec_id);
	int max_channels = format_policy ? format_policy->max_channels : 2;
	const AVCodec *codec = avcodec_find_decoder(par->codec_id);
	AVCodecContext *decoder = avcodec_alloc_context3(codec);
	AVPacket *packet = av_packet_alloc();
	AVFrame *frame = av_frame_alloc();
	AVStream *stream = ctx->streams[input->stream_index];
	int ret = AVERROR(ENOMEM);

	if (!codec) {
		ret = AVERROR_DECODER_NOT_FOUND;
		goto done;
	}
	if (!decoder || !packet || !frame)
		goto done;
	/* Decode priming samples too, so a bad first packet cannot be skipped. */
	decoder->flags2 |= AV_CODEC_FLAG2_SKIP_MANUAL;
	decoder->err_recognition = AV_EF_EXPLODE;
	decoder->pkt_timebase = stream->time_base;
	ret = avcodec_parameters_to_context(decoder, par);
	if (ret < 0 || (ret = avcodec_open2(decoder, codec, NULL)) < 0)
		goto done;
	do {
		av_packet_unref(packet);
		ret = av_read_frame(ctx, packet);
		if (ret < 0)
			goto done;
	} while (packet->stream_index != input->stream_index);
	ret = AVERROR_INVALIDDATA;
	if (packet->flags & AV_PKT_FLAG_CORRUPT ||
	    av_packet_get_side_data(packet, AV_PKT_DATA_ENCRYPTION_INFO, NULL) ||
	    av_packet_get_side_data(packet, AV_PKT_DATA_ENCRYPTION_INIT_INFO, NULL))
		goto done;
	ret = avcodec_send_packet(decoder, packet);
	if (ret < 0)
		goto done;
	ret = avcodec_receive_frame(decoder, frame);
	if (ret == AVERROR(EAGAIN))
		ret = AVERROR_INVALIDDATA;
	if (ret < 0)
		goto done;
	input->channels = frame->ch_layout.nb_channels;
	input->sample_rate = frame->sample_rate;
	if (input->channels < 1 || input->channels > max_channels ||
	    input->sample_rate <= 0 || frame->nb_samples <= 0 ||
	    frame->decode_error_flags ||
	    (frame->flags & AV_FRAME_FLAG_CORRUPT))
		ret = AVERROR_INVALIDDATA;
done:
	av_frame_free(&frame);
	av_packet_free(&packet);
	avcodec_free_context(&decoder);
	return ret;
}

static char *tag(FfInput *input, const char *key)
{
	AVFormatContext *ctx = input->format;
	AVDictionaryEntry *entry = av_dict_get(ctx->metadata, key, NULL, 0);

	if (!entry)
		entry = av_dict_get(ctx->streams[input->stream_index]->metadata, key, NULL, 0);
	return entry ? entry->value : NULL;
}

static int tag_number(const char *value)
{
	gint64 number = value ? g_ascii_strtoll(value, NULL, 10) : 0;

	return number > 0 && number <= G_MAXINT ? number : 0;
}

static gint64 container_duration_ms(gint64 duration, AVRational tb)
{
	if (duration <= 0 || tb.num <= 0 || tb.den <= 0)
		return -1;
	if (tb.num > G_MAXINT64 / 1000)
		return -1;
	gint64 factor = (gint64) tb.num * 1000;

	if (duration > (G_MAXINT64 / 2) / factor)
		return -1;
	gint64 ms = av_rescale_q(duration, tb, (AVRational){ 1, 1000 });

	return ms > 0 && ms <= G_MAXINT ? ms : -1;
}

static gint64 format_duration_ms(gint64 duration)
{
	if (duration <= 0 || duration > (gint64) G_MAXINT * AV_TIME_BASE / 1000)
		return -1;
	gint64 ms = av_rescale(duration, 1000, AV_TIME_BASE);

	return ms > 0 && ms <= G_MAXINT ? ms : -1;
}

static gint64 valid_bitrate(gint64 bitrate)
{
	return bitrate > 0 && bitrate <= G_MAXINT ? bitrate : -1;
}

static void read_metadata(FfInput *input, gboolean bounded)
{
	AVFormatContext *ctx = input->format;
	AVStream *audio = ctx->streams[input->stream_index];
	InputTags *tags = &input->tags;

	tags->title = g_strdup(tag(input, "title"));
	tags->artist = g_strdup(tag(input, "artist"));
	if (!tags->artist)
		tags->artist = g_strdup(tag(input, "album_artist"));
	tags->album = g_strdup(tag(input, "album"));
	tags->genre = g_strdup(tag(input, "genre"));
	tags->comment = g_strdup(tag(input, "comment"));
	tags->track = tag_number(tag(input, "track"));
	tags->date = g_strdup(tag(input, "date"));
	if (!tags->date)
		tags->date = g_strdup(tag(input, "year"));
	tags->year = tag_number(tags->date);
	input->duration_ms = input->bitrate_bps = -1;
	if (bounded)
		return;
	if (audio->duration > 0)
		input->duration_ms = container_duration_ms(audio->duration,
							   audio->time_base);
	else if (ctx->duration > 0)
		input->duration_ms = format_duration_ms(ctx->duration);
	input->bitrate_bps = valid_bitrate(audio->codecpar->bit_rate);
	if (input->bitrate_bps < 0)
		input->bitrate_bps = valid_bitrate(ctx->bit_rate);
}

static gboolean metadata_bounded(const FfPolicy *policy, const AVFormatContext *format, gboolean bounded)
{
	return bounded && !(policy->duration_from_header && policy->duration_from_header(format->iformat));
}
int ff_input_open(const char *path, const FfPolicy *policy, FfCancel *cancel,
		  FfInput **out)
{
	gboolean bounded = TRUE;
	gint64 probe_limit = PROBE_LIMIT;

	*out = NULL;
	ff_log_init();
	if (ff_interrupted(cancel))
		return AVERROR_EXIT;
	if (!path || g_uri_peek_scheme(path) || !policy ||
	    !policy->identify || (!policy->demuxers && !policy->formats))
		return AVERROR(EINVAL);
	FfInput *input = g_new0(FfInput, 1);
	int ret = local_open(path, cancel, input);

	if (ret < 0)
		goto fail;
	LocalFile *file = input->io->opaque;
	const AVInputFormat *format = policy->identify(input->io, &bounded,
						       &probe_limit);

	if (!bounded)
		file->remaining = -1;
	else if (probe_limit != PROBE_LIMIT)
		file->remaining = MAX(probe_limit, 0);
	ret = AVERROR_INVALIDDATA;
	if (!format || (policy->validate && !policy->validate(input->io, format)))
		goto fail;
	ret = open_demuxer(input, format, policy);
	if (ret == 0 && !policy->metadata_only)
		input->format->probesize = 16384;
	if (ret < 0 || (!policy->metadata_only &&
			(ret = check_audio(input, policy)) < 0))
		goto fail;
	if (policy->metadata_only) {
		if (bounded)
			input->format->probesize = 16384;
		ret = avformat_find_stream_info(input->format, NULL);
		if (ret < 0 || !file->remaining || ff_interrupted(cancel)) {
			ret = AVERROR_INVALIDDATA;
			goto fail;
		}
		read_metadata(input, metadata_bounded(policy, input->format, bounded));
		*out = input;
		return 0;
	}
	avformat_close_input(&input->format);
	if (bounded && probe_limit != PROBE_LIMIT)
		file->remaining = probe_limit;
	ret = open_demuxer(input, format, policy);
	if (ret < 0)
		goto fail;
	if (bounded) {
		input->format->probesize = 16384;
		ret = avformat_find_stream_info(input->format, NULL);
		if (ret < 0)
			goto fail;
	}
	if (!file->remaining || ff_interrupted(cancel)) {
		ret = AVERROR_INVALIDDATA;
		goto fail;
	}
	/* The reopened sample entry can describe the AAC core instead of its output. */
	AVCodecParameters *par = input->format->streams[input->stream_index]->codecpar;

	par->sample_rate = input->sample_rate;
	if (par->ch_layout.nb_channels != input->channels) {
		av_channel_layout_uninit(&par->ch_layout);
		av_channel_layout_default(&par->ch_layout, input->channels);
	}
	file->remaining = -1;
	read_metadata(input, metadata_bounded(policy, input->format, bounded));
	*out = input;
	return 0;
fail:
	ff_input_close(input);
	return ff_interrupted(cancel) ? AVERROR_EXIT : ret;
}
