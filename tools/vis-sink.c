#include <glib.h>
#include "../xmms/plugin.h"

static gint64 epoch;
static gint bytes_per_second;
static gint written;
static guint writes, underruns, overruns;
static gint worst;

static int sink_open(AFormat fmt, int rate, int channels)
{
	if ((fmt != FMT_S16_NE && fmt != FMT_S16_LE) ||
	    channels < 1 || channels > 2)
		return 0;
	bytes_per_second = rate * channels * 2;
	written = 0;
	writes = underruns = overruns = worst = 0;
	epoch = g_get_monotonic_time();
	return 1;
}

static int sink_time(void)
{
	return (g_get_monotonic_time() - epoch) / 1000;
}

static int sink_written(void)
{
	return (gint64) written * 1000 / bytes_per_second;
}

static void sink_write(void *ptr, int length)
{
	gint delay;

	(void) ptr;
	delay = sink_written() - sink_time();
	if (writes && delay < 0)
	{
		underruns++;
		worst = MAX(worst, -delay);
	}
	if (delay > 60)
		overruns++;
	writes++;
	written += length;
	delay = sink_written() - sink_time() - 60;
	if (delay > 0)
		g_usleep(delay * 1000);
}

static int sink_free(void) { return 65536; }
static int sink_playing(void) { return 0; }
static void sink_close(void)
{
	g_printerr("sink writes=%u late=%u ahead=%u worst_ms=%d\n",
		   writes, underruns, overruns, worst);
}

OutputPlugin *get_oplugin_info(void)
{
	static OutputPlugin plugin = {
		.description = "Measurement sink",
		.open_audio = sink_open, .write_audio = sink_write,
		.close_audio = sink_close, .buffer_free = sink_free,
		.buffer_playing = sink_playing, .output_time = sink_time,
		.written_time = sink_written,
	};

	return &plugin;
}
