#include <errno.h>
#include <limits.h>
#include <string.h>
#include <glib/gstdio.h>
#include <libavformat/avio.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>

#include "Input/ffaudio/policy.h"
#include "Input/ffmpeg/decoder.h"
#include "Input/ffmpeg/io.h"
#include "Input/ffmpeg/probe.h"
#include "Input/ffmpeg/stream.h"
#include "audio-fixture.h"
#include "ffaudio-http-fixture.h"
#include "input-harness.h"
#include "libxmms/configfile.h"

#ifndef FFAUDIO_MODULE
#define FFAUDIO_MODULE ""
#endif

extern AVIOContext *__real_avio_alloc_context(
	unsigned char *buffer, int buffer_size, int write_flag, void *opaque,
	int (*read_packet)(void *opaque, uint8_t *buf, int buf_size),
	int (*write_packet)(void *opaque, uint8_t *buf, int buf_size),
	int64_t (*seek)(void *opaque, int64_t offset, int whence));
extern void __real_av_free(void *ptr);

static gboolean fail_avio_context;
static gboolean avio_context_failed;
static guint avio_context_calls;
static void *failed_avio_buffer;
static gboolean failed_avio_buffer_freed;

static void arm_avio_context_failure(void)
{
	fail_avio_context = TRUE;
	avio_context_failed = FALSE;
	avio_context_calls = 0;
	failed_avio_buffer = NULL;
	failed_avio_buffer_freed = FALSE;
}

AVIOContext *__wrap_avio_alloc_context(
	unsigned char *buffer, int buffer_size, int write_flag, void *opaque,
	int (*read_packet)(void *opaque, uint8_t *buf, int buf_size),
	int (*write_packet)(void *opaque, uint8_t *buf, int buf_size),
	int64_t (*seek)(void *opaque, int64_t offset, int whence))
{
	avio_context_calls++;
	if (fail_avio_context)
	{
		g_assert_nonnull(buffer);
		fail_avio_context = FALSE;
		avio_context_failed = TRUE;
		failed_avio_buffer = buffer;
		return NULL;
	}
	return __real_avio_alloc_context(buffer, buffer_size, write_flag,
					 opaque, read_packet, write_packet,
					 seek);
}

void __wrap_av_free(void *ptr)
{
	if (ptr && ptr == failed_avio_buffer)
		failed_avio_buffer_freed = TRUE;
	__real_av_free(ptr);
}

static void assert_failed_after_buffer(void)
{
	g_assert_true(avio_context_failed);
	g_assert_cmpuint(avio_context_calls, ==, 1);
	g_assert_nonnull(failed_avio_buffer);
	g_assert_true(failed_avio_buffer_freed);
}

static void test_production_avio_partial_init(const char *local_path)
{
	for (int round = 0; round < 3; round++)
	{
		AVIOContext *io = NULL;
		void (*free_fn)(void *) = NULL;

		arm_avio_context_failure();
		g_assert_cmpint(ff_local_open(local_path, NULL, &io, &free_fn),
				==, AVERROR(ENOMEM));
		g_assert_null(io);
		g_assert_null(free_fn);
		assert_failed_after_buffer();
	}
	static const guint8 body[] = { 0 };
	FfHttpServerOptions server_options = {
		.body = body,
		.body_len = sizeof body,
	};
	GError *error = NULL;
	FfHttpServer *server = ff_http_server_start(&server_options, &error);

	g_assert_no_error(error);
	g_assert_nonnull(server);
	g_autofree gchar *url = g_strdup_printf(
		"http://127.0.0.1:%u/avio-failure",
		ff_http_server_port(server));
	FfHttpOptions http = {
		.buffer_kb = 4,
		.prebuffer_percent = 0,
		.timeout_ms = 2000,
	};

	for (int round = 0; round < 3; round++)
	{
		FfInput *input = NULL;

		arm_avio_context_failure();
		g_assert_cmpint(ff_input_open_url(url, &ffaudio_policy, &http,
						  NULL, &input),
				==, AVERROR(ENOMEM));
		g_assert_null(input);
		assert_failed_after_buffer();
	}
	g_assert_cmpuint(ff_http_server_requests(server), ==, 3);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
}

typedef struct
{
	FfIoBase base;
	const guint8 *data;
	gsize length;
	gsize position;
	int *freed;
} MemIo;

static void mem_io_close(void *opaque)
{
	MemIo *io = opaque;

	g_assert_nonnull(io);
	g_assert_nonnull(io->freed);
	(*io->freed)++;
	g_free(io);
}

static int mem_io_read(void *opaque, uint8_t *buffer, int size)
{
	MemIo *io = opaque;

	if (ff_interrupted(io->base.cancel))
		return AVERROR_EXIT;
	if (io->base.remaining == 0)
		return AVERROR_EOF;
	if (io->base.remaining > 0)
		size = MIN(size, (int) io->base.remaining);
	if (io->position >= io->length)
		return AVERROR_EOF;
	gsize count = MIN((gsize) size, io->length - io->position);

	memcpy(buffer, io->data + io->position, count);
	io->position += count;
	if (io->base.remaining > 0)
		io->base.remaining -= (gint64) count;
	return (int) count;
}

static int64_t mem_io_seek(void *opaque, int64_t offset, int whence)
{
	MemIo *io = opaque;
	int64_t target;

	if (ff_interrupted(io->base.cancel))
		return AVERROR_EXIT;
	if (whence == AVSEEK_SIZE)
		return (int64_t) io->length;
	whence &= ~AVSEEK_FORCE;
	switch (whence)
	{
	case SEEK_SET:
		target = offset;
		break;
	case SEEK_CUR:
		target = (int64_t) io->position + offset;
		break;
	case SEEK_END:
		target = (int64_t) io->length + offset;
		break;
	default:
		return AVERROR(EINVAL);
	}
	if (target < 0 || target > (int64_t) io->length)
		return AVERROR(EINVAL);
	io->position = (gsize) target;
	return target;
}

static AVIOContext *mem_io_new(const GByteArray *data, FfCancel *cancel,
			       int *freed, gboolean fail_context, int *stage)
{
	MemIo *io = g_new0(MemIo, 1);
	uint8_t *buffer = av_malloc(FF_IO_BUFFER);

	*stage = 0;
	if (!buffer)
	{
		*stage = 1;
		g_free(io);
		return NULL;
	}
	io->base.cancel = cancel;
	io->base.remaining = FF_DEFAULT_PROBE_LIMIT;
	io->data = data->data;
	io->length = data->len;
	io->freed = freed;
	if (fail_context)
		av_max_alloc(1);
	AVIOContext *avio = avio_alloc_context(
		buffer, FF_IO_BUFFER, 0, io, mem_io_read, NULL,
		mem_io_seek);

	if (fail_context)
		av_max_alloc(INT_MAX);
	if (!avio)
	{
		*stage = 2;
		av_free(buffer);
		g_free(io);
		return NULL;
	}
	return avio;
}

static GByteArray *fixture_bytes(const char *path)
{
	gchar *contents = NULL;
	gsize length = 0;
	gboolean ok = g_file_get_contents(path, &contents, &length, NULL);

	g_assert_true(ok);
	return g_byte_array_new_take((guint8 *) contents, length);
}

static const size_t alloc_limits[] = {
	1, 64, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768,
	65536, 1048576, INT_MAX
};

static void test_allocation_failures(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("audio-sanitizer-alloc");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "alloc");
	g_autofree gchar *path = audio_fixture_encode_verified(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "alloc.m4a", NULL,
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	GByteArray *bytes = fixture_bytes(path);
	AVIOContext *local_io = NULL;
	void (*local_free)(void *) = NULL;

	av_max_alloc(1);
	int ret = ff_local_open(path, NULL, &local_io, &local_free);
	av_max_alloc(INT_MAX);
	g_assert_cmpint(ret, ==, AVERROR(ENOMEM));
	g_assert_null(local_io);
	g_assert_null(local_free);
	test_production_avio_partial_init(path);

	int open_failures = 0, open_successes = 0;
	int buffer_failures = 0, context_failures = 0;

	for (gsize i = 0; i < G_N_ELEMENTS(alloc_limits); i++)
	{
		int freed = 0, stage = 0;
		FfInput *input = NULL;

		av_max_alloc(alloc_limits[i]);
		AVIOContext *io = mem_io_new(bytes, NULL, &freed, FALSE,
					     &stage);
		if (!io)
		{
			g_assert_cmpint(freed, ==, 0);
			if (stage == 1)
				buffer_failures++;
			else
				context_failures++;
			ret = AVERROR(ENOMEM);
		}
		else
		{
			ret = ff_input_open_io(io, &ffaudio_policy, NULL,
					       mem_io_close, &input);
		}
		av_max_alloc(INT_MAX);
		if (ret == 0)
		{
			g_assert_nonnull(input);
			open_successes++;
			g_assert_cmpint(freed, ==, 0);
			ff_input_close(input);
			g_assert_cmpint(freed, ==, 1);
		}
		else
		{
			g_assert_null(input);
			open_failures++;
			if (io)
				g_assert_cmpint(freed, ==, 1);
		}
	}
	{
		int freed = 0, stage = 0;

		av_max_alloc(INT_MAX);
		AVIOContext *io = mem_io_new(bytes, NULL, &freed, TRUE,
					     &stage);
		g_assert_null(io);
		g_assert_cmpint(stage, ==, 2);
		g_assert_cmpint(freed, ==, 0);
		context_failures++;
	}
	g_assert_cmpint(buffer_failures, >, 0);
	g_assert_cmpint(context_failures, >, 0);
	g_assert_cmpint(open_failures, >, 0);
	g_assert_cmpint(open_successes, >, 0);

	int decoder_failures = 0, decoder_successes = 0;
	int read_successes = 0;

	for (gsize i = 0; i < G_N_ELEMENTS(alloc_limits); i++)
	{
		FfInput *input = NULL;
		FfDecoder *decoder = NULL;

		g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input),
				==, 0);
		av_max_alloc(alloc_limits[i]);
		ret = ff_decoder_open(input->format, input->stream_index, NULL,
				      &decoder);
		if (ret == 0)
		{
			g_assert_nonnull(decoder);
			decoder_successes++;
			FfPcm pcm;
			ret = ff_decoder_read(decoder, &pcm);
			if (ret == 0)
			{
				read_successes++;
				if (ff_decoder_seek(decoder, 50) == 0)
					(void) ff_decoder_read(decoder, &pcm);
			}
		}
		else
		{
			g_assert_null(decoder);
			decoder_failures++;
		}
		av_max_alloc(INT_MAX);
		ff_decoder_close(decoder);
		ff_input_close(input);
	}
	g_assert_cmpint(decoder_failures, >, 0);
	g_assert_cmpint(decoder_successes, >, 0);
	g_assert_cmpint(read_successes, >, 0);

	FfInput *input = NULL;
	FfDecoder *decoder = NULL;
	FfPcm pcm;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index,
					NULL, &decoder), ==, 0);
	av_max_alloc(1);
	ret = ff_decoder_read(decoder, &pcm);
	av_max_alloc(INT_MAX);
	g_assert_cmpint(ret, ==, AVERROR(ENOMEM));
	g_assert_cmpint(ff_decoder_seek(decoder, 0), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	ff_decoder_close(decoder);

	FfCancel cancel = { 0 };
	ff_cancel_request(&cancel);
	decoder = NULL;
	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index,
					&cancel, &decoder), ==, AVERROR_EXIT);
	g_assert_null(decoder);
	ff_decoder_close(NULL);
	ff_input_close(input);
	g_byte_array_unref(bytes);
}

static void wait_for_drain(InputPlugin *plugin, InputCapture *audio)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&audio->playing_calls))
	{
		gint64 now = g_get_monotonic_time();

		g_assert_cmpint(plugin->get_time(), >=, 0);
		g_assert_cmpint(now, <, deadline);
		g_usleep(1000);
	}
	g_assert_cmpint(plugin->get_time(), ==, 250);
}

static void test_repeated_lifecycle(gconstpointer data)
{
	const char *module = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("audio-sanitizer-lifecycle");
	GError *error = NULL;
	AudioFixturePcm first_spec =
		audio_fixture_tone_clip(48000, 96000, 1, 440.0);
	AudioFixturePcm second_spec =
		audio_fixture_tone_clip(48000, 96000, 1, 660.0);

	audio_fixture_begin_case(ctx, "lifecycle");
	g_autofree gchar *first = audio_fixture_encode_verified(
		ctx, &first_spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "first.m4a",
		NULL, &error);

	g_assert_no_error(error);
	error = NULL;
	g_autofree gchar *second = audio_fixture_encode_verified(
		ctx, &second_spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "second.m4a",
		NULL, &error);
	g_assert_no_error(error);

	for (int round = 0; round < 3; round++)
	{
		InputCapture audio;
		InputPlugin *plugin = input_harness_open(module, &audio);

		input_harness_set_capacity(&audio, 1024 * 1024);
		input_harness_set_busy(&audio, TRUE);
		input_harness_set_output_clock(&audio, 250);
		plugin->play_file(first);
		input_harness_wait_for(&audio.writes, 1, "lifecycle writes");
		plugin->pause(TRUE);
		g_assert_true(audio.paused);
		g_usleep(5 * 1000);
		plugin->pause(FALSE);
		g_assert_false(audio.paused);
		wait_for_drain(plugin, &audio);
		g_atomic_int_set(&audio.playing_calls, 0);
		g_atomic_int_set(&audio.flushes, 0);
		plugin->seek(1);
		input_harness_wait_flush(&audio, 1000,
					 "lifecycle seek during drain");
		g_assert_cmpint(audio.flush_time, ==, 1000);
		plugin->stop();
		g_assert_cmpint(audio.closes, ==, 1);

		input_harness_set_capacity(&audio, 1024 * 1024);
		input_harness_set_busy(&audio, TRUE);
		input_harness_set_output_clock(&audio, 250);
		plugin->play_file(first);
		input_harness_wait_for(&audio.writes, 1,
				       "lifecycle switch writes");
		plugin->play_file(second);
		wait_for_drain(plugin, &audio);
		plugin->stop();
		g_assert_cmpint(audio.opens, >=, 3);
		g_assert_cmpint(audio.closes, ==, audio.opens);
		input_harness_close();
	}
}

int main(int argc, char **argv)
{
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_free(cfg);
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/audio-sanitizer/allocation-failures",
			test_allocation_failures);
	if (FFAUDIO_MODULE[0])
		g_test_add_data_func(
			"/audio-sanitizer/repeated-lifecycle-ffaudio",
			(gpointer) FFAUDIO_MODULE, test_repeated_lifecycle);
	return g_test_run();
}
