/* Simulated output plugin: drains written audio at real time so the
 * pacing test exercises clock and back-pressure without hardware. */

#include <glib.h>
#include <string.h>

#include "xmms/plugin.h"

#define RATE 44100
#define CHANNELS 2
#define SAMPLE_BYTES 2
#define CAPACITY_BYTES (256 * 1024)

static gint64 opened_at_usec;
static gint64 written_bytes;

static int sim_open(AFormat fmt, int rate, int nch)
{
	(void) fmt;
	(void) rate;
	(void) nch;
	opened_at_usec = g_get_monotonic_time();
	written_bytes = 0;
	return 1;
}

static void sim_write(void *ptr, int length)
{
	(void) ptr;
	written_bytes += length;
}

static void sim_close(void)
{
	written_bytes = 0;
}

static void sim_flush(int time)
{
	(void) time;
}

static void sim_pause(short paused)
{
	(void) paused;
}

static gint64 drained_bytes(void)
{
	gint64 elapsed_usec = g_get_monotonic_time() - opened_at_usec;
	gint64 drained = elapsed_usec * RATE * CHANNELS * SAMPLE_BYTES
		/ G_GINT64_CONSTANT(1000000);

	return CLAMP(drained, 0, written_bytes);
}

static int sim_free(void)
{
	gint64 used = written_bytes - drained_bytes();

	return (int) CLAMP(CAPACITY_BYTES - used, 0, CAPACITY_BYTES);
}

static int sim_playing(void)
{
	return written_bytes > 0;
}

static int sim_output_time(void)
{
	return (int) (drained_bytes() / (RATE * CHANNELS * SAMPLE_BYTES / 1000));
}

static int sim_written_time(void)
{
	return (int) (written_bytes /
		      (RATE * CHANNELS * SAMPLE_BYTES / 1000));
}

OutputPlugin *get_oplugin_info(void)
{
	static OutputPlugin plugin = {
		.description = "pacing simulation output",
		.open_audio = sim_open,
		.write_audio = sim_write,
		.close_audio = sim_close,
		.flush = sim_flush,
		.pause = sim_pause,
		.buffer_free = sim_free,
		.buffer_playing = sim_playing,
		.output_time = sim_output_time,
		.written_time = sim_written_time,
	};

	return &plugin;
}
