#include "xmms/plugin.h"

static int fixture_open(AFormat fmt, int rate, int nch)
{
	(void) fmt;
	(void) rate;
	(void) nch;
	return 1;
}

static void fixture_write(void *ptr, int length)
{
	(void) ptr;
	(void) length;
}

static void fixture_close(void) {}
static void fixture_flush(int time) { (void) time; }
static void fixture_pause(short paused) { (void) paused; }
static int fixture_free(void) { return 65536; }
static int fixture_playing(void) { return 1; }
static int fixture_output_time(void) { return 0; }
static int fixture_written_time(void) { return 0; }

OutputPlugin *get_oplugin_info(void)
{
	static OutputPlugin plugin = {
		.description = "pacing fixture output",
		.open_audio = fixture_open,
		.write_audio = fixture_write,
		.close_audio = fixture_close,
		.flush = fixture_flush,
		.pause = fixture_pause,
		.buffer_free = fixture_free,
		.buffer_playing = fixture_playing,
		.output_time = fixture_output_time,
		.written_time = fixture_written_time,
	};

	return &plugin;
}
