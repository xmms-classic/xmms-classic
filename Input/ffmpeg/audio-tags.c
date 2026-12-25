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
						gboolean *bounded,
						gint64 *probe_limit)
{
	(void) probe_limit;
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
	if (!memcmp(header, "fLaC", 4))
		return av_find_input_format("flac");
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
		return codec == AV_CODEC_ID_OPUS ||
			codec == AV_CODEC_ID_VORBIS;
	if (format == av_find_input_format("flac"))
		return codec == AV_CODEC_ID_FLAC;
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
	.demuxers = "mov,aac,ogg,flac,asf,ape",
	.identify = audio_tags_identify,
	.accepts = audio_tags_accepts,
	.metadata_only = TRUE,
};

static gchar *copy_tag(const gchar *value)
{
	return value && *value ? g_strdup(value) : NULL;
}

static gboolean png_dimensions(const guint8 *data, gsize length,
			       guint *width, guint *height)
{
	static const guint8 signature[8] = {
		0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a
	};
	guint32 w, h;

	if (length < 24 || memcmp(data, signature, sizeof signature) != 0 ||
	    memcmp(data + 12, "IHDR", 4) != 0)
		return FALSE;
	w = AV_RB32(data + 16);
	h = AV_RB32(data + 20);
	if (!w || !h)
		return FALSE;
	*width = w;
	*height = h;
	return TRUE;
}

static gboolean jpeg_dimensions(const guint8 *data, gsize length,
				guint *width, guint *height)
{
	gsize pos = 2;

	if (length < 4 || data[0] != 0xff || data[1] != 0xd8)
		return FALSE;
	while (pos < length)
	{
		guint8 marker;
		guint segment;

		if (data[pos] != 0xff)
			return FALSE;
		while (pos < length && data[pos] == 0xff)
			pos++;
		if (pos >= length)
			return FALSE;
		marker = data[pos++];
		if (marker == 0xd9 || marker == 0xda)
			return FALSE;
		if (marker == 0x01 || (marker >= 0xd0 && marker <= 0xd7))
			continue;
		if (pos + 2 > length)
			return FALSE;
		segment = ((guint) data[pos] << 8) | data[pos + 1];
		if (segment < 2 || pos + segment > length)
			return FALSE;
		if ((marker >= 0xc0 && marker <= 0xc3) ||
		    (marker >= 0xc5 && marker <= 0xc7) ||
		    (marker >= 0xc9 && marker <= 0xcb) ||
		    (marker >= 0xcd && marker <= 0xcf))
		{
			guint w, h;

			if (segment < 7)
				return FALSE;
			h = ((guint) data[pos + 3] << 8) | data[pos + 4];
			w = ((guint) data[pos + 5] << 8) | data[pos + 6];
			if (!w || !h)
				return FALSE;
			*width = w;
			*height = h;
			return TRUE;
		}
		pos += segment;
	}
	return FALSE;
}

static gboolean gif_dimensions(const guint8 *data, gsize length,
			       guint *width, guint *height)
{
	guint w, h;

	if (length < 10 ||
	    (memcmp(data, "GIF87a", 6) != 0 &&
	     memcmp(data, "GIF89a", 6) != 0))
		return FALSE;
	w = AV_RL16(data + 6);
	h = AV_RL16(data + 8);
	if (!w || !h)
		return FALSE;
	*width = w;
	*height = h;
	return TRUE;
}

static gboolean bmp_dimensions(const guint8 *data, gsize length,
			       guint *width, guint *height)
{
	guint32 header;
	guint w, h;

	if (length < 22 || data[0] != 'B' || data[1] != 'M')
		return FALSE;
	header = AV_RL32(data + 14);
	if (header == 12)
	{
		w = AV_RL16(data + 18);
		h = AV_RL16(data + 20);
	}
	else if (header >= 40)
	{
		gint32 sw, sh;

		if (length < 26)
			return FALSE;
		sw = (gint32) AV_RL32(data + 18);
		sh = (gint32) AV_RL32(data + 22);
		if (sw <= 0 || sh == 0 || sh == G_MININT)
			return FALSE;
		w = (guint) sw;
		h = sh < 0 ? (guint) (-(gint64) sh) : (guint) sh;
	}
	else
		return FALSE;
	if (!w || !h)
		return FALSE;
	*width = w;
	*height = h;
	return TRUE;
}

static gboolean artwork_dimensions(const guint8 *data, gsize length,
				   guint *width, guint *height)
{
	return png_dimensions(data, length, width, height) ||
	       jpeg_dimensions(data, length, width, height) ||
	       gif_dimensions(data, length, width, height) ||
	       bmp_dimensions(data, length, width, height);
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
	tags->album_artist = copy_tag(input->tags.album_artist);
	tags->composer = copy_tag(input->tags.composer);
	tags->disc = input->tags.disc;
	ff_input_close(input);
	return TRUE;
}

static gboolean artwork_from_input(FfInput *input, guint max_bytes,
				   guint max_pixels, AudioArtwork *artwork)
{
	AVFormatContext *format = input->format;

	for (unsigned i = 0; i < format->nb_streams; i++)
	{
		AVStream *stream = format->streams[i];
		const AVPacket *packet = &stream->attached_pic;
		guint width, height;

		if (!(stream->disposition & AV_DISPOSITION_ATTACHED_PIC))
			continue;
		if (!packet->data || packet->size <= 0)
			continue;
		if ((guint64) packet->size > max_bytes)
			continue;
		if (!artwork_dimensions(packet->data, (gsize) packet->size,
					&width, &height))
			continue;
		if ((guint64) width * height > max_pixels)
			continue;
		artwork->bytes = g_bytes_new(packet->data,
					     (gsize) packet->size);
		artwork->width = width;
		artwork->height = height;
		return TRUE;
	}
	return FALSE;
}

gboolean xmms_audio_artwork_provider_read(const char *path, guint max_bytes,
					  guint max_pixels,
					  AudioArtwork *artwork)
{
	FfInput *input = NULL;
	gboolean found;

	if (!artwork)
		return FALSE;
	memset(artwork, 0, sizeof *artwork);
	if (!max_bytes || !max_pixels)
		return FALSE;
	if (ff_input_open(path, &audio_tags_policy, NULL, &input) < 0)
		return FALSE;
	found = artwork_from_input(input, max_bytes, max_pixels, artwork);
	ff_input_close(input);
	if (!found)
		memset(artwork, 0, sizeof *artwork);
	return found;
}
