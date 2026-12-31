#ifndef OUTPUT_CORE_FIXTURE_H
#define OUTPUT_CORE_FIXTURE_H

#include <glib.h>
#include <string.h>

#include "output_core_internal.h"

typedef struct
{
	output_core *core;
	GByteArray *written;
	GString *log;
	int device_buffer;
	gboolean writable;
	gboolean reopen_ok;
	int reopen_calls;
	int process_calls;
	int close_calls;
	OutputCoreFormat effect_format;
} Fixture;

static void log_event(Fixture *f, const char *event)
{
	g_string_append(f->log, event);
	g_string_append_c(f->log, ' ');
}

static int fake_write_chunk(void *ctx, const char *buf, int len)
{
	Fixture *f = ctx;

	log_event(f, "write");
	g_byte_array_append(f->written, (const guint8 *) buf, len);
	return len;
}

static int fake_device_buffer_used(void *ctx)
{
	Fixture *f = ctx;

	return f->device_buffer;
}

static gboolean fake_wait_writable(void *ctx, int timeout_us)
{
	Fixture *f = ctx;

	(void) timeout_us;
	return f->writable;
}

static gboolean fake_reopen(void *ctx)
{
	Fixture *f = ctx;

	f->reopen_calls++;
	log_event(f, "reopen");
	return f->reopen_ok;
}

static void fake_after_drain(void *ctx)
{
	log_event(ctx, "drain");
}

static void fake_pause_begin(void *ctx)
{
	log_event(ctx, "pause");
}

static void fake_unpause(void *ctx)
{
	log_event(ctx, "unpause");
}

static void fake_flush_begin(void *ctx)
{
	log_event(ctx, "flush");
}

static void fake_close_device(void *ctx)
{
	Fixture *f = ctx;

	f->close_calls++;
	log_event(f, "close");
}

static const OutputCoreOps ops = {
	.write_chunk = fake_write_chunk,
	.device_buffer_used = fake_device_buffer_used,
	.wait_writable = fake_wait_writable,
	.reopen = fake_reopen,
	.after_drain = fake_after_drain,
	.pause_begin = fake_pause_begin,
	.unpause = fake_unpause,
	.flush_begin = fake_flush_begin,
	.close_device = fake_close_device,
};

static void fake_get_format(void *ctx, OutputCoreFormat *fmt)
{
	Fixture *f = ctx;

	*fmt = f->effect_format;
}

static int fake_process(void *ctx, gpointer *data, int len)
{
	Fixture *f = ctx;

	f->process_calls++;
	log_event(f, "process");
	if (len > 0)
		((guint8 *) *data)[0] ^= 0xff;
	return len;
}

static const OutputCoreEffectOps effects = {
	.get_format = fake_get_format,
	.process = fake_process,
};

static OutputCoreFormat fmt16(int rate, int channels)
{
	OutputCoreFormat f;

	memset(&f, 0, sizeof(f));
	f.platform_tag = 0;
	f.frequency = rate;
	f.channels = channels;
	f.bps = rate * channels * 2;
	f.kind = OUTPUT_SAMPLE_S16;
	f.native_endian = TRUE;

	return f;
}

static Fixture *fixture_new(void)
{
	Fixture *f = g_new0(Fixture, 1);

	f->written = g_byte_array_new();
	f->log = g_string_new(NULL);
	f->writable = TRUE;
	f->reopen_ok = TRUE;
	f->core = output_core_new(&ops, f);
	output_core_set_effects(f->core, &effects, f);
	return f;
}

static void fixture_start(Fixture *f, int buffer_size, int prebuffer_size,
			  int reserve, int chunk_size, gboolean realtime)
{
	OutputCoreFormat in = fmt16(44100, 2);

	f->effect_format = in;
	output_core_set_formats(f->core, &in, &in, &in);
	g_assert_true(output_core_start(f->core, buffer_size, prebuffer_size,
					reserve, chunk_size, realtime, FALSE));
}

static void fixture_free(Fixture *f)
{
	output_core_stop(f->core);
	output_core_destroy(f->core);
	g_byte_array_free(f->written, TRUE);
	g_string_free(f->log, TRUE);
	g_free(f);
}

static void drain(Fixture *f)
{
	int guard = 0;

	while (output_core_used(f->core) > 0 && guard++ < 1000)
		output_core_pump_once(f->core);
}

#endif
