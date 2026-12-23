#include "../xmms/plugin.h"

#include <stdio.h>
#include <string.h>
#include <unistd.h>

static int eof;
static int decode_failure;
static int stalled;
static long silence[160];
static InputPlugin plugin;

static int kind(const char *path, const char *expected)
{
	char buffer[32];
	FILE *file = fopen(path, "rb");
	size_t count;

	if (!file)
		return 0;
	count = fread(buffer, 1, sizeof buffer - 1, file);
	fclose(file);
	buffer[count] = '\0';
	return !strncmp(buffer, expected, strlen(expected));
}

static int claim(char *path)
{
	return kind(path, "fixture-ok") || kind(path, "fixture-meta") ||
	       kind(path, "fixture-decode") || kind(path, "fixture-stall");
}

static void song_info(char *path, char **title, int *length)
{
	if (kind(path, "fixture-meta"))
		return;
	*title = g_strdup("fixture");
	*length = 100;
}

static void play(char *path)
{
	eof = stalled = decode_failure = 0;
	if (kind(path, "fixture-decode"))
	{
		decode_failure = 1;
		return;
	}
	if (!plugin.output->open_audio(FMT_S16_NE, 8000, 1))
		return;
	if (kind(path, "fixture-stall"))
	{
		stalled = 1;
		return;
	}
	plugin.output->write_audio(silence, sizeof silence);
	eof = 1;
}

static int get_time(void)
{
	if (decode_failure)
		return -2;
	if (stalled)
		for (;;)
			pause();
	if (eof)
		return -1;
	return 0;
}

static int open_audio(AFormat format, int rate, int channels)
{
	(void) format;
	(void) rate;
	(void) channels;
	return 1;
}

static void write_audio(void *data, int size)
{
	(void) data;
	(void) size;
}

static void close_audio(void) {}
static void flush(int time) { (void) time; }
static void pause_audio(short paused) { (void) paused; }
static int buffer_free(void) { return 65536; }
static int buffer_playing(void) { return 0; }
static int output_time(void) { return 0; }
static void stop(void) {}

static OutputPlugin output = {
	.open_audio = open_audio,
	.write_audio = write_audio,
	.close_audio = close_audio,
	.flush = flush,
	.pause = pause_audio,
	.buffer_free = buffer_free,
	.buffer_playing = buffer_playing,
	.output_time = output_time,
	.written_time = output_time,
};

InputPlugin *get_iplugin_info(void)
{
	if (!plugin.description)
	{
		plugin.description = "Audio library fixture input";
		plugin.is_our_file = claim;
		plugin.play_file = play;
		plugin.stop = stop;
		plugin.get_time = get_time;
		plugin.get_song_info = song_info;
		plugin.output = &output;
	}
	return &plugin;
}
