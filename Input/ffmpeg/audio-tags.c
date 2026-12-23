#include "../audio-tags.h"
#include "probe.h"

#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavutil/intreadwrite.h>

static gboolean adts_header(const guint8 *header, int length)
{
	if (length < 7 || header[0] != 255 || (header[1] & 0xf6) != 0xf0 ||
	    ((header[2] >> 2) & 15) >= 13)
		return FALSE;
	int frame_size = (AV_RB24(header + 3) >> 5) & 0x1fff;

	return frame_size > ((header[1] & 1) ? 7 : 9);
}

static const AVInputFormat *audio_tags_identify(AVIOContext *io,
						gboolean *bounded)
{
	static const guint8 asf_guid[16] = {
		0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
		0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c
	};
	guint8 header[16];
	int got = avio_read(io, header, sizeof header);

	*bounded = FALSE;
	if (got < 4)
		return NULL;
	if (!memcmp(header, "OggS", 4))
		return av_find_input_format("ogg");
	if (got >= 8 && !memcmp(header + 4, "ftyp", 4))
		return av_find_input_format("mov");
	if (!memcmp(header, "MAC ", 4))
		return av_find_input_format("ape");
	if (got >= 16 && !memcmp(header, asf_guid, sizeof asf_guid))
		return av_find_input_format("asf");
	if (!memcmp(header, "ID3", 3))
	{
		int length = 0;

		if (got < 10)
			return NULL;
		for (int i = 6; i < 10; i++)
		{
			if (header[i] & 128)
				return NULL;
			length = length * 128 + header[i];
		}
		if (length > 32 * 1024 || avio_seek(io, 10, SEEK_SET) < 0 ||
		    avio_skip(io, length + ((header[5] & 16) ? 10 : 0)) < 0 ||
		    avio_read(io, header, 7) != 7)
			return NULL;
		*bounded = TRUE;
		return adts_header(header, 7) ?
			av_find_input_format("aac") : NULL;
	}
	if (adts_header(header, got))
	{
		*bounded = TRUE;
		return av_find_input_format("aac");
	}
	return NULL;
}

static gboolean audio_tags_accepts(const AVInputFormat *format,
				   enum AVCodecID codec)
{
	if (format == av_find_input_format("ogg"))
		return codec == AV_CODEC_ID_OPUS;
	if (format == av_find_input_format("mov"))
		return codec == AV_CODEC_ID_AAC || codec == AV_CODEC_ID_ALAC;
	if (format == av_find_input_format("aac"))
		return codec == AV_CODEC_ID_AAC;
	if (format == av_find_input_format("asf"))
		return codec == AV_CODEC_ID_WMAV1 ||
			codec == AV_CODEC_ID_WMAV2 ||
			codec == AV_CODEC_ID_WMAPRO ||
			codec == AV_CODEC_ID_WMALOSSLESS ||
			codec == AV_CODEC_ID_WMAVOICE;
	if (format == av_find_input_format("ape"))
		return codec == AV_CODEC_ID_APE;
	return FALSE;
}

static const FfPolicy audio_tags_policy = {
	.demuxers = "mov,aac,ogg,asf,ape",
	.identify = audio_tags_identify,
	.accepts = audio_tags_accepts,
	.metadata_only = TRUE,
};

static gchar *copy_tag(const gchar *value)
{
	return value && *value ? g_strdup(value) : NULL;
}

gboolean xmms_audio_tags_provider_read(const char *path, AudioTags *tags)
{
	FfInput *input = NULL;

	if (!tags)
		return FALSE;
	memset(tags, 0, sizeof *tags);
	if (ff_input_open(path, &audio_tags_policy, NULL, &input) < 0)
		return FALSE;
	tags->artist = copy_tag(input->tags.artist);
	tags->title = copy_tag(input->tags.title);
	tags->album = copy_tag(input->tags.album);
	tags->track = input->tags.track;
	tags->year = input->tags.year;
	tags->date = copy_tag(input->tags.date);
	tags->genre = copy_tag(input->tags.genre);
	tags->comment = copy_tag(input->tags.comment);
	ff_input_close(input);
	return TRUE;
}
