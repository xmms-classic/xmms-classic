#include <glib.h>
#include <string.h>

#include "output_core_internal.h"

typedef struct
{
	output_core *core;
	GByteArray *written;
	gboolean reopen_ok;
	int reopen_calls;
	OutputCoreFormat format;
} RecoveryFixture;

static int recovery_write(void *ctx, const char *buf, int len)
{
	RecoveryFixture *f = ctx;

	g_byte_array_append(f->written, (const guint8 *) buf, len);
	return len;
}

static gboolean recovery_reopen(void *ctx)
{
	RecoveryFixture *f = ctx;

	f->reopen_calls++;
	return f->reopen_ok;
}

static void recovery_get_format(void *ctx, OutputCoreFormat *fmt)
{
	RecoveryFixture *f = ctx;

	*fmt = f->format;
}

static const OutputCoreOps recovery_ops = {
	.write_chunk = recovery_write,
	.reopen = recovery_reopen,
};

static const OutputCoreEffectOps recovery_effects = {
	.get_format = recovery_get_format,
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

static void test_reopen_failure_recovers_explicitly(void)
{
	RecoveryFixture f = { 0 };
	OutputCoreFormat in = fmt16(44100, 2);
	char data[100] = { 0 };

	f.written = g_byte_array_new();
	f.format = in;
	f.core = output_core_new(&recovery_ops, &f);
	output_core_set_effects(f.core, &recovery_effects, &f);
	output_core_set_formats(f.core, &in, &in, &in);
	g_assert_true(output_core_start(f.core, 4096, 0, 0, 100, FALSE,
					FALSE));
	f.format = fmt16(22050, 2);
	f.reopen_ok = FALSE;

	g_assert_false(output_core_write(f.core, data, sizeof(data)));
	g_assert_false(output_core_is_going(f.core));
	g_assert_true(output_core_failed(f.core));
	g_assert_false(output_core_recover(f.core));
	g_assert_true(output_core_failed(f.core));
	g_assert_false(output_core_is_going(f.core));

	f.reopen_ok = TRUE;
	g_assert_true(output_core_recover(f.core));
	g_assert_false(output_core_failed(f.core));
	g_assert_true(output_core_is_going(f.core));
	g_assert_true(output_core_write(f.core, data, sizeof(data)));
	g_assert_true(output_core_pump_once(f.core));
	g_assert_cmpuint(f.written->len, ==, sizeof(data));

	output_core_destroy(f.core);
	g_byte_array_unref(f.written);
}

void output_core_recovery_register_tests(void)
{
	g_test_add_func("/output-core/reopen-failure-recovers-explicitly",
			test_reopen_failure_recovers_explicitly);
}
