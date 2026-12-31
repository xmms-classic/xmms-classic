#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <libavformat/avio.h>
#include <libavutil/error.h>

#include "Input/ffaudio/policy.h"
#include "Input/ffmpeg/decoder.h"
#include "Input/ffmpeg/io.h"
#include "Input/ffmpeg/net_i.h"
#include "Input/ffmpeg/probe.h"
#include "audio-fixture.h"

typedef enum
{
	MEM_IO_NONE,
	MEM_IO_EAGAIN_ONCE,
	MEM_IO_EIO,
	MEM_IO_ENOMEM,
	MEM_IO_SHORT_READS
} MemIoFault;

typedef struct
{
	FfIoBase base;
	const guint8 *data;
	gsize length;
	gsize position;
	gsize chunk;
	MemIoFault fault;
	gsize fail_at;
	gboolean failed_once;
	int *freed;
	int *fired;
} MemIo;

static guint32 stress_seed(void)
{
	const char *raw = g_getenv("XMMS_AUDIO_STRESS_SEED");
	gchar *end = NULL;
	guint64 value;

	if (!raw || !*raw)
		return 0x240u;
	value = g_ascii_strtoull(raw, &end, 0);
	if (!end || *end || value == 0 || value > G_MAXUINT32)
		g_error("invalid XMMS_AUDIO_STRESS_SEED=%s", raw);
	return (guint32) value;
}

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
	gsize available = io->length - io->position;
	gsize count = MIN((gsize) size, available);
	gboolean injectable = io->fault == MEM_IO_EAGAIN_ONCE ||
		io->fault == MEM_IO_EIO || io->fault == MEM_IO_ENOMEM;

	if (!io->failed_once && injectable && count > 0 &&
	    io->fail_at < io->position + count)
	{
		io->failed_once = TRUE;
		if (io->fired)
			(*io->fired)++;
		if (io->fault == MEM_IO_EAGAIN_ONCE)
			return AVERROR(EAGAIN);
		if (io->fault == MEM_IO_EIO)
			return AVERROR(EIO);
		return AVERROR(ENOMEM);
	}
	if (io->fault == MEM_IO_SHORT_READS)
		count = MIN(count, io->chunk ? io->chunk : 7);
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

static AVIOContext *mem_io_new(const GByteArray *data, gsize length,
			       MemIoFault fault, gsize fail_at,
			       gsize chunk, FfCancel *cancel, int *freed,
			       int *fired)
{
	MemIo *io = g_new0(MemIo, 1);
	uint8_t *buffer = av_malloc(FF_IO_BUFFER);

	io->base.cancel = cancel;
	io->base.remaining = FF_DEFAULT_PROBE_LIMIT;
	io->data = data->data;
	io->length = length;
	io->chunk = chunk;
	io->fault = fault;
	io->fail_at = fail_at;
	io->freed = freed;
	io->fired = fired;
	AVIOContext *avio = buffer ? avio_alloc_context(
		buffer, FF_IO_BUFFER, 0, io, mem_io_read, NULL,
		mem_io_seek) : NULL;

	g_assert_nonnull(avio);
	return avio;
}

static void free_io_context(AVIOContext *io, int *freed)
{
	if (io)
	{
		mem_io_close(io->opaque);
		av_freep(&io->buffer);
		avio_context_free(&io);
	}
}

static void open_memory_case(const GByteArray *data, gsize length,
			     MemIoFault fault, gsize fail_at, gsize chunk,
			     FfCancel *cancel)
{
	int freed = 0;
	int fired = 0;
	AVIOContext *io = mem_io_new(data, length, fault, fail_at, chunk,
				     cancel, &freed, &fired);
	FfInput *input = NULL;
	int ret = ff_input_open_io(io, &ffaudio_policy, cancel, mem_io_close,
				   &input);

	if (ret == 0)
	{
		g_assert_nonnull(input);
		g_assert_cmpint(freed, ==, 0);
		ff_input_close(input);
	}
	else
	{
		g_assert_null(input);
		g_assert_cmpint(freed, ==, 1);
	}
	g_assert_cmpint(freed, ==, 1);
	gboolean injectable = fault == MEM_IO_EAGAIN_ONCE ||
		fault == MEM_IO_EIO || fault == MEM_IO_ENOMEM;

	g_assert_cmpint(fired, ==, injectable ? 1 : 0);
}

static GByteArray *fixture_bytes(AudioFixtureContext *ctx, const char *path)
{
	gchar *contents = NULL;
	gsize length = 0;

	gboolean ok = g_file_get_contents(path, &contents, &length, NULL);

	g_assert_true(ok);
	GByteArray *bytes = g_byte_array_new_take((guint8 *) contents, length);
	return bytes;
}

static void test_fixture_corruption(void)
{
	guint32 seed = stress_seed();
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("audio-stress-corruption");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_set_seed(ctx, seed);
	audio_fixture_begin_case(ctx, "seeded");
	g_autofree gchar *clean = audio_fixture_encode_verified(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "clean.m4a",
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_assert_nonnull(clean);
	g_test_message("audio-stress: seed=0x%08x; tool=\"%s\"; recipe=\"tone 14928 frames 48000 Hz mono 440 Hz M4A AAC; deterministic derived edits\"; rerun=\"%s XMMS_AUDIO_STRESS_SEED=0x%08x\"",
		       seed, audio_fixture_tool_version(ctx),
		       audio_fixture_rerun_command(ctx), seed);

	static const AudioFixtureEditKind edits[] = {
		AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG,
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE
	};
	for (gsize i = 0; i < G_N_ELEMENTS(edits); i++)
	{
		const AudioFixtureEditInfo *info =
			audio_fixture_edit_info(edits[i]);
		g_autofree gchar *name = g_strdup_printf("edit-%s.m4a",
							 info->name);
		g_autofree gchar *path = audio_fixture_derive(
			ctx, clean, name, edits[i], 0,
			seed ^ (guint32) (0x101u * (i + 1)), &error);
		g_assert_no_error(error);
		g_assert_nonnull(path);
		for (int repeat = 0; repeat < 4; repeat++)
		{
			FfInput *input = NULL;
			int ret = ff_input_open(path, &ffaudio_policy, NULL,
						&input);
			if (ret == 0)
			{
				g_assert_nonnull(input);
				ff_input_close(input);
			}
			else
				g_assert_null(input);
		}
	}

	GByteArray *bytes = fixture_bytes(ctx, clean);
	gsize offsets[] = {
		0, 1, 4, 16, 24, bytes->len / 4, bytes->len / 2,
		bytes->len - 16, bytes->len - 1
	};
	for (gsize i = 0; i < G_N_ELEMENTS(offsets); i++)
	{
		gsize length = offsets[i] < bytes->len ? offsets[i] : bytes->len;
		if (length == 0)
			continue;
		for (int kind = 0; kind < 3; kind++)
		{
			MemIoFault fault = kind == 0 ? MEM_IO_SHORT_READS :
				kind == 1 ? MEM_IO_ENOMEM : MEM_IO_EIO;
			gsize fail_at = (i * 7 + (gsize) seed) % length;
			open_memory_case(bytes, length, fault, fail_at,
					 1 + (seed + i) % 13, NULL);
		}
	}
	open_memory_case(bytes, bytes->len, MEM_IO_EAGAIN_ONCE,
			 (seed % bytes->len), 0, NULL);
	g_byte_array_unref(bytes);
}

static void test_injected_io_and_partial_init(void)
{
	guint32 seed = stress_seed();
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("audio-stress-injected");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_set_seed(ctx, seed);
	audio_fixture_begin_case(ctx, "injected");
	g_autofree gchar *clean = audio_fixture_encode_verified(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "clean.m4a", NULL,
		&error);
	g_assert_no_error(error);
	GByteArray *bytes = fixture_bytes(ctx, clean);

	ff_input_close(NULL);
	ff_decoder_close(NULL);
	ff_net_close(NULL);
	FfInput *input = NULL;
	g_assert_cmpint(ff_input_open_io(NULL, &ffaudio_policy, NULL, NULL,
					 &input), ==, AVERROR(EINVAL));
	g_assert_null(input);
	{
		int freed = 0;
		AVIOContext *io = mem_io_new(bytes, bytes->len,
					     MEM_IO_NONE, 0, 0, NULL,
					     &freed, NULL);
		int ret = ff_input_open_io(io, &ffaudio_policy, NULL,
					   mem_io_close, &input);
		g_assert_cmpint(ret, ==, 0);
		g_assert_nonnull(input);
		ff_input_close(input);
		g_assert_cmpint(freed, ==, 1);
		input = NULL;
	}
	{
		int freed = 0;
		AVIOContext *io = mem_io_new(bytes, bytes->len,
					     MEM_IO_NONE, 0, 0, NULL,
					     &freed, NULL);
		int ret = ff_input_open_io(io, NULL, NULL, mem_io_close,
					   &input);
		g_assert_cmpint(ret, ==, AVERROR(EINVAL));
		g_assert_null(input);
		g_assert_cmpint(freed, ==, 1);
		(void) io;
	}
	for (int round = 0; round < 8; round++)
	{
		FfCancel cancel = { 0 };
		gsize length = (bytes->len * (gsize) (round + 1)) /
			(gsize) 12 + (seed % 17);
		gsize fail_at = (seed + (guint32) round * 4099u) % length;
		MemIoFault fault = round % 3 == 0 ? MEM_IO_ENOMEM :
			round % 3 == 1 ? MEM_IO_EIO : MEM_IO_EAGAIN_ONCE;

		if (length > bytes->len)
			length = bytes->len;
		if (length == 0)
			length = bytes->len;
		open_memory_case(bytes, length, fault, fail_at,
				 round % 2 ? 5 : 0, &cancel);
		if (round == 3)
		{
			int freed = 0;
			AVIOContext *io = mem_io_new(bytes, bytes->len,
						     MEM_IO_NONE, 0, 0,
						     &cancel, &freed, NULL);
			ff_cancel_request(&cancel);
			int ret = ff_input_open_io(io, &ffaudio_policy, &cancel,
						   mem_io_close, &input);
			g_assert_cmpint(ret, ==, AVERROR_EXIT);
			g_assert_null(input);
			g_assert_cmpint(freed, ==, 1);
			(void) io;
		}
	}
	FfInput *opened = NULL;
	g_assert_cmpint(ff_input_open(clean, &ffaudio_policy, NULL, &opened), ==,
			0);
	for (int repeat = 0; repeat < 12; repeat++)
	{
		FfDecoder *decoder = NULL;
		FfPcm pcm;

		g_assert_cmpint(ff_decoder_open(opened->format,
						opened->stream_index, NULL,
						&decoder), ==, 0);
		g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
		g_assert_cmpint(ff_decoder_seek(decoder, 100 + repeat), ==, 0);
		g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
		ff_decoder_close(decoder);
	}
	ff_input_close(opened);
	g_byte_array_unref(bytes);
}

static void test_send_eagain(void)
{
	guint32 seed = stress_seed();
	guint8 fill[4096];
	guint8 buffer[8192];

	memset(fill, 0x5a, sizeof fill);
	memset(buffer, 0x3c, sizeof buffer);
	for (int round = 0; round < 12; round++)
	{
		int sv[2];
		int pair = socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC,
				      0, sv);

		g_assert_cmpint(pair, ==, 0);
		for (int i = 0; i < 2; i++)
		{
			int flags = fcntl(sv[i], F_GETFL, 0);
			g_assert_cmpint(flags, >=, 0);
			g_assert_cmpint(fcntl(sv[i], F_SETFL,
					      flags | O_NONBLOCK), ==, 0);
		}
		int size = 4096 + (int) ((seed + (guint32) round * 131u) % 8192u);
		int sndbuf = size;

		(void) setsockopt(sv[0], SOL_SOCKET, SO_SNDBUF, &sndbuf,
				  sizeof sndbuf);
		for (;;)
		{
			ssize_t wrote = send(sv[0], fill, sizeof fill,
					     MSG_NOSIGNAL | MSG_DONTWAIT);
			if (wrote < 0)
			{
				g_assert_cmpint(errno, ==, EAGAIN);
				break;
			}
		}
		FfNetConn conn = { .fd = sv[0], .fd_owned = FALSE };
		FfCancel cancel = { 0 };
		gint64 deadline = g_get_monotonic_time() + 50 * G_TIME_SPAN_MILLISECOND;
		int ret = ff_net_write(&conn, buffer, sizeof buffer, &cancel,
				       deadline);

		g_assert_cmpint(ret, ==, AVERROR(ETIMEDOUT));

		ff_cancel_request(&cancel);
		ret = ff_net_write(&conn, buffer, sizeof buffer, &cancel,
				   g_get_monotonic_time() +
				   5 * G_TIME_SPAN_SECOND);
		g_assert_cmpint(ret, ==, AVERROR_EXIT);

		for (;;)
		{
			ssize_t got = recv(sv[1], fill, sizeof fill, 0);
			if (got < 0)
			{
				g_assert_cmpint(errno, ==, EAGAIN);
				break;
			}
		}
		g_atomic_int_set(&cancel.requested, 0);
		conn.cancel = &cancel;
		gint64 write_deadline = g_get_monotonic_time() +
			5 * G_TIME_SPAN_SECOND;
		int written = ff_net_write(&conn, buffer, 64, &cancel,
					   write_deadline);
		ssize_t received = recv(sv[1], fill, sizeof fill, 0);

		g_assert_cmpint(written, ==, 0);
		g_assert_cmpint(received, ==, 64);
		close(sv[0]);
		close(sv[1]);
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/audio-stress/fixture-corruption",
			test_fixture_corruption);
	g_test_add_func("/audio-stress/injected-io-and-partial-init",
			test_injected_io_and_partial_init);
	g_test_add_func("/audio-stress/send-eagain", test_send_eagain);
	return g_test_run();
}
