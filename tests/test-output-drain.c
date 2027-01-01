#include <glib.h>
#include <string.h>

#include "output_core_internal.h"

#define DRAIN_TRAP_TIMEOUT_US (2 * G_TIME_SPAN_SECOND)

typedef struct
{
	gboolean fails;
} Sink;

static int sink_write(void *ctx, const char *buf, int len)
{
	(void) buf;
	return ((Sink *) ctx)->fails ? 0 : len;
}

static const OutputCoreOps ops = {
	.write_chunk = sink_write,
};

static gboolean run_drain(gboolean fails, gboolean threaded)
{
	Sink sink = { fails };
	output_core *core = output_core_new(&ops, &sink);
	OutputCoreFormat fmt;
	char data[64];
	gboolean drained;

	memset(data, 0, sizeof(data));
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 100, FALSE,
					threaded));
	g_assert_true(output_core_write(core, data, sizeof(data)));
	drained = output_core_drain(core);
	output_core_stop(core);
	output_core_destroy(core);

	return drained;
}

static void test_drain_returns_when_write_fails(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, DRAIN_TRAP_TIMEOUT_US, 0);
		g_test_trap_assert_passed();
		return;
	}

	g_assert_false(run_drain(TRUE, FALSE));
	g_assert_false(run_drain(TRUE, TRUE));
}

static void test_drain_reports_success(void)
{
	g_assert_true(run_drain(FALSE, FALSE));
	g_assert_true(run_drain(FALSE, TRUE));
}

/* The final delay sample is rejected as incoherent: the worker releases
   its transfer between the sample and the recheck, so the stale
   empty-device answer cannot establish emptiness and the exhausted
   fallback keeps the stored position below the written clock. */
#define STALE_RETRY_ATTEMPTS 8

typedef struct
{
	output_core *core;
	int calls;
} StaleRelease;

static int stale_release_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static int stale_release_device_buffer_used(void *ctx)
{
	StaleRelease *sr = ctx;

	sr->calls++;
	if (sr->calls == STALE_RETRY_ATTEMPTS)
	{
		/* The worker transfer lands after the last sample. */
		output_core_pump_once(sr->core);
		return 0;
	}
	return sr->calls > STALE_RETRY_ATTEMPTS ? 176 : 0;
}

static const OutputCoreOps stale_release_ops = {
	.write_chunk = stale_release_write_chunk,
	.device_buffer_used = stale_release_device_buffer_used,
};

static void test_stale_final_sample_clamps(void)
{
	StaleRelease sr = { 0 };
	OutputCoreFormat fmt;
	char tail[176];

	memset(tail, 0x5a, sizeof tail);
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	sr.core = output_core_new(&stale_release_ops, &sr);
	output_core_set_formats(sr.core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(sr.core, 65536, 0, 0, 8820, FALSE,
					FALSE));
	output_core_set_prebuffer(sr.core, FALSE);
	output_core_flush(sr.core, 1000, FALSE, TRUE, TRUE);
	g_assert_cmpint(output_core_written_time(sr.core), ==, 1000);
	g_assert_true(output_core_write(sr.core, tail, sizeof tail));

	sr.core->transfer_pending = TRUE;
	g_assert_cmpint(output_core_output_time(sr.core), ==, 999);
	g_assert_cmpint(sr.calls, ==, STALE_RETRY_ATTEMPTS);
	g_assert_true(output_core_playing(sr.core));

	/* The released transfer holds: the next query holds position. */
	g_assert_cmpint(output_core_output_time(sr.core), ==, 999);
	g_assert_true(output_core_playing(sr.core));

	output_core_stop(sr.core);
	output_core_destroy(sr.core);
}

/* A write that reports backpressure is not a failure: the pump keeps
   the bytes queued and retries through wait_writable. */
typedef struct
{
	int calls;
	int blocked;
	int queued;
} BusySink;

static int busy_sink_write(void *ctx, const char *buf, int len)
{
	(void) buf;
	BusySink *sink = ctx;
	return ++sink->calls > sink->blocked ? len : OUTPUT_CORE_WRITE_BUSY;
}

static int busy_sink_used(void *ctx)
{
	return ((BusySink *) ctx)->queued;
}

static const OutputCoreOps busy_ops = {
	.write_chunk = busy_sink_write,
	.device_buffer_used = busy_sink_used,
};

static void test_busy_write_retries_without_failure(void)
{
	BusySink bs = { .blocked = 1 };
	output_core *core;
	OutputCoreFormat fmt;
	char data[64];
	int guard = 0;

	memset(data, 0, sizeof(data));
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(&busy_ops, &bs);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 100, FALSE,
					FALSE));
	g_assert_true(output_core_write(core, data, sizeof(data)));

	while (output_core_used(core) > 0 && guard++ < 10)
		output_core_pump_once(core);

	g_assert_cmpint(bs.calls, ==, 2);
	g_assert_cmpint(output_core_used(core), ==, 0);
	g_assert_false(output_core_failed(core));
	g_assert_true(output_core_is_going(core));
	output_core_stop(core);
	output_core_destroy(core);
}

static void test_busy_limit(void)
{
	BusySink sink = { .blocked = 800, .queued = 64 };
	output_core *core = output_core_new(&busy_ops, &sink);
	OutputCoreFormat fmt;
	char data[176] = { 0 };

	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 176, FALSE, FALSE));
	g_assert_true(output_core_write(core, data, sizeof(data)));
	for (int i = 0; i < 400; i++)
		output_core_pump_once(core);
	sink.queued -= 4;
	for (int i = 0; i < 401; i++)
		output_core_pump_once(core);
	g_assert_cmpint(sink.calls, ==, 801);
	g_assert_cmpint(output_core_ring_used(core), ==, 0);
	sink.blocked = 1400;
	g_assert_true(output_core_write(core, data, sizeof(data)));
	for (int i = 0; i < 498; i++)
		output_core_pump_once(core);
	g_assert_true(output_core_is_going(core));
	g_assert_false(output_core_drain(core));
	g_assert_cmpint(sink.calls, ==, 1301);
	g_assert_cmpint(output_core_output_time(core), ==, -2);
	output_core_stop(core);
	output_core_destroy(core);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/output-drain/busy-limit",
			test_busy_limit);
	g_test_add_func("/output-drain/busy-write-retries",
			test_busy_write_retries_without_failure);
	g_test_add_func("/output-drain/returns-on-failed-write",
			test_drain_returns_when_write_fails);
	g_test_add_func("/output-drain/reports-success",
			test_drain_reports_success);
	g_test_add_func("/output-drain/stale-final-sample-clamps",
			test_stale_final_sample_clamps);

	return g_test_run();
}
