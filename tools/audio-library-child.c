#include "audio-library-child.h"

#include <string.h>
#include <unistd.h>

typedef struct
{
	AFormat format;
	guint opens, closes;
	gint64 bytes;
} DiscardSink;

static DiscardSink discard;

gchar *xmms_get_gentitle_format(void)
{
	return "%p - %t";
}

static int discard_open(AFormat format, int rate, int channels)
{
	if (rate <= 0 || channels <= 0)
		return 0;
	discard.format = format;
	discard.opens++;
	return 1;
}

static void discard_write(void *data, int size)
{
	if (data && size > 0)
		discard.bytes += size;
}

static void discard_close(void)
{
	discard.closes++;
}

static void discard_flush(int time)
{
	(void) time;
}

static void discard_pause(short paused)
{
	(void) paused;
}

static int discard_free(void)
{
	return 65536;
}

static int discard_playing(void)
{
	return 0;
}

static int discard_time(void)
{
	return 0;
}

static OutputPlugin discard_output = {
	.open_audio = discard_open,
	.write_audio = discard_write,
	.close_audio = discard_close,
	.flush = discard_flush,
	.pause = discard_pause,
	.buffer_free = discard_free,
	.buffer_playing = discard_playing,
	.output_time = discard_time,
	.written_time = discard_time,
};

static void discard_info(char *title, int length, int bitrate, int rate,
			 int channels)
{
	(void) title;
	(void) length;
	(void) bitrate;
	(void) rate;
	(void) channels;
}

static void discard_vis(int time, AFormat format, int channels, int size,
			void *data)
{
	(void) time;
	(void) format;
	(void) channels;
	(void) size;
	(void) data;
}

AudioLibraryOutcome audio_library_child_validate(const gchar *path,
						 GPtrArray *plugins)
{
	InputPlugin *chosen = NULL;

	for (guint i = 0; i < plugins->len && !chosen; i++)
	{
		InputPlugin *plugin = ((LoadedPlugin *) g_ptr_array_index(
			plugins, i))->plugin;
		if (plugin->is_our_file((char *) path))
			chosen = plugin;
	}
	if (!chosen)
		return AUDIO_LIBRARY_UNSUPPORTED;
	if (chosen->get_song_info)
	{
		gchar *title = NULL;
		gint length = -1;
		gboolean ok;

		chosen->get_song_info((char *) path, &title, &length);
		ok = (title && *title) || length >= 0;
		g_free(title);
		if (!ok)
			return AUDIO_LIBRARY_METADATA_FAILURE;
	}
	discard = (DiscardSink){ 0 };
	chosen->output = &discard_output;
	chosen->set_info = discard_info;
	chosen->add_vis_pcm = discard_vis;
	chosen->play_file((char *) path);
	int last = -1;
	while ((last = chosen->get_time ? chosen->get_time() : -1) >= 0)
		g_usleep(1000);
	if (chosen->stop)
		chosen->stop();
	if (last == -2 || discard.opens == 0 || discard.bytes <= 0)
		return AUDIO_LIBRARY_DECODE_ERROR;
	return AUDIO_LIBRARY_FULLY_DECODED;
}
