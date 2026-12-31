#include "output-core-fixture.h"

typedef struct
{
	output_core *core;
	GByteArray *device;
	guint64 played;
	gint interleave;
} Coherence;

static int coherence_write_chunk(void *ctx, const char *buf, int len)
{
	Coherence *c = ctx;

	g_byte_array_append(c->device, (const guint8 *) buf, len);
	return len;
}

static int coherence_device_buffer_used(void *ctx)
{
	Coherence *c = ctx;

	while (c->interleave > 0)
	{
		c->interleave--;
		output_core_pump_once(c->core);
	}
	return c->device->len - (int) c->played;
}

static const OutputCoreOps coherence_ops = {
	.write_chunk = coherence_write_chunk,
	.device_buffer_used = coherence_device_buffer_used,
};

static void test_output_time_transfer_coherence(void)
{
	Coherence c = { 0 };
	OutputCoreFormat fmt = fmt16(44100, 2);
	char data[44100];

	memset(data, 0, sizeof(data));
	c.device = g_byte_array_new();
	c.core = output_core_new(&coherence_ops, &c);
	output_core_set_formats(c.core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(c.core, 65536, 0, 0, 8820, FALSE,
					FALSE));
	output_core_set_prebuffer(c.core, FALSE);
	g_assert_true(output_core_write(c.core, data, sizeof data));

	g_assert_true(output_core_pump_once(c.core));
	g_assert_true(output_core_pump_once(c.core));
	g_assert_true(output_core_pump_once(c.core));
	g_assert_true(output_core_pump_once(c.core));
	g_assert_cmpuint(output_core_output_bytes(c.core), ==, 35280);
	g_assert_cmpuint(output_core_used(c.core), ==, 8820);

	c.played = 17640;
	g_assert_cmpint(output_core_output_time(c.core), ==, 100);

	c.interleave = 1;
	g_assert_cmpint(output_core_output_time(c.core), ==, 100);
	c.interleave = 0;
	g_assert_cmpint(output_core_output_time(c.core), ==, 100);
	g_assert_cmpuint(output_core_output_bytes(c.core), ==, 44100);
	g_assert_cmpuint(c.device->len, ==, 44100);
	g_assert_true(output_core_is_going(c.core));

	output_core_stop(c.core);
	output_core_destroy(c.core);
	g_byte_array_free(c.device, TRUE);
}

static output_core *fail_probe_core;

static void fail_probe_assert_visible(void)
{
	g_assert_true(output_core_failed(fail_probe_core));
	g_assert_false(output_core_is_going(fail_probe_core));
	g_assert_true(output_core_flush_pending(fail_probe_core));
}

static void test_fail_publication_visible(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);
	output_core_write(f->core, data, sizeof(data));
	output_core_flush(f->core, 500, TRUE, TRUE, TRUE);
	g_assert_true(output_core_flush_pending(f->core));

	fail_probe_core = f->core;
	output_core_fail_probe = fail_probe_assert_visible;
	output_core_fail(f->core);
	output_core_fail_probe = NULL;
	fail_probe_core = NULL;

	g_assert_true(output_core_failed(f->core));
	g_assert_false(output_core_is_going(f->core));
	g_assert_false(output_core_flush_pending(f->core));

	fixture_free(f);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/output-core/output-time-transfer-coherence",
			test_output_time_transfer_coherence);
	g_test_add_func("/output-core/fail-publication-visible",
			test_fail_publication_visible);

	return g_test_run();
}
