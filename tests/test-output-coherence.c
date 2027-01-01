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

/* A sink without a device-delay callback: the query must snapshot the
   last published position instead of spinning behind a blocked write. */
static int snapshot_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static const OutputCoreOps snapshot_ops = {
	.write_chunk = snapshot_write_chunk,
};

static output_core *snapshot_start(const OutputCoreOps *ops, void *ctx)
{
	OutputCoreFormat fmt = fmt16(44100, 2);
	output_core *core;

	core = output_core_new(ops, ctx);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 65536, 0, 0, 8820, FALSE,
					FALSE));
	output_core_set_prebuffer(core, FALSE);
	return core;
}

static void fill_played(output_core *core)
{
	char data[44100];

	memset(data, 0, sizeof(data));
	g_assert_true(output_core_write(core, data, sizeof data));
	while (output_core_used(core) > 0)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpuint(output_core_output_bytes(core), ==, 44100);
}

/* The sink without a delay callback must answer from its last published
   position instead of spinning behind a blocked write; the 2 s subprocess
   watchdog rejects a hang, the frozen position pins the answer. */
static void test_output_time_blocked_write_snapshot_body(void)
{
	output_core *core;
	int time;

	core = snapshot_start(&snapshot_ops, NULL);
	fill_played(core);

	core->transfer_pending = TRUE;
	time = output_core_output_time(core);
	g_assert_cmpint(time, ==, 250);
	core->transfer_pending = FALSE;

	output_core_stop(core);
	output_core_destroy(core);
}

static void test_output_time_blocked_write_snapshot(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 2 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_passed();
		return;
	}

	test_output_time_blocked_write_snapshot_body();
}

static int bounded_device_buffer_used(void *ctx)
{
	(void) ctx;
	return 17640;
}

static const OutputCoreOps bounded_ops = {
	.write_chunk = snapshot_write_chunk,
	.device_buffer_used = bounded_device_buffer_used,
};

static void test_output_time_blocked_device_write_bounded_body(void)
{
	output_core *core;
	int time;

	core = snapshot_start(&bounded_ops, NULL);
	fill_played(core);
	g_assert_cmpint(output_core_output_time(core), ==, 150);

	core->transfer_pending = TRUE;
	time = output_core_output_time(core);
	g_assert_cmpint(time, ==, 150);
	core->transfer_pending = FALSE;

	output_core_stop(core);
	output_core_destroy(core);
}

static void test_output_time_blocked_device_write_bounded(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 2 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_passed();
		return;
	}

	test_output_time_blocked_device_write_bounded_body();
}

static int unknown_device_buffer_used(void *ctx)
{
	Fixture *f = ctx;

	return f->device_buffer;
}

static const OutputCoreOps unknown_delay_ops = {
	.write_chunk = snapshot_write_chunk,
	.device_buffer_used = unknown_device_buffer_used,
};

static void test_output_time_unknown_delay_freezes(void)
{
	Fixture f = { 0 };
	output_core *core;

	f.device_buffer = 17640;
	core = snapshot_start(&unknown_delay_ops, &f);
	fill_played(core);
	g_assert_cmpint(output_core_output_time(core), ==, 150);

	f.device_buffer = -1;
	g_assert_cmpint(output_core_output_time(core), ==, 150);
	f.device_buffer = 17640;
	g_assert_cmpint(output_core_output_time(core), ==, 150);

	output_core_stop(core);
	output_core_destroy(core);
}

typedef struct
{
	output_core *core;
	int device_used;
} FailQuery;

static int fail_query_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static int fail_query_device_buffer_used(void *ctx)
{
	FailQuery *fq = ctx;

	output_core_fail(fq->core);
	return fq->device_used;
}

static const OutputCoreOps fail_query_ops = {
	.write_chunk = fail_query_write_chunk,
	.device_buffer_used = fail_query_device_buffer_used,
};

static void test_output_time_failure_during_query(void)
{
	FailQuery fq = { 0 };
	char data[8820];

	memset(data, 0, sizeof(data));
	fq.device_used = 4410;
	fq.core = snapshot_start(&fail_query_ops, &fq);
	g_assert_true(output_core_write(fq.core, data, sizeof data));
	g_assert_true(output_core_pump_once(fq.core));

	g_assert_cmpint(output_core_output_time(fq.core), ==, -2);
	g_assert_true(output_core_failed(fq.core));

	output_core_stop(fq.core);
	output_core_destroy(fq.core);
}

/* Failure published between the adapter's preliminary check and the core
   entry must answer -2, not the stopped core's 0. */
static void test_output_time_entry_failure(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);
	output_core_write(f->core, data, sizeof(data));
	output_core_fail(f->core);

	g_assert_cmpint(output_core_output_time(f->core), ==, -2);

	fixture_free(f);
}

/* The exhausted-retry fallback revalidates the status too: failure that
   lands during the final attempt is reported instead of the last stored
   position. The retry count matches OUTPUT_TIME_ATTEMPTS. */
#define RETRY_ATTEMPTS 8

typedef struct
{
	output_core *core;
	int calls;
} RetryFail;

static int retry_fail_device_buffer_used(void *ctx)
{
	RetryFail *rf = ctx;

	rf->calls++;
	if (rf->calls == RETRY_ATTEMPTS)
		output_core_fail(rf->core);
	return 17640;
}

static const OutputCoreOps retry_fail_ops = {
	.write_chunk = fail_query_write_chunk,
	.device_buffer_used = retry_fail_device_buffer_used,
};

static void test_output_time_exhausted_retry_failure(void)
{
	RetryFail rf = { 0 };
	char data[8820];

	memset(data, 0, sizeof(data));
	rf.core = snapshot_start(&retry_fail_ops, &rf);
	g_assert_true(output_core_write(rf.core, data, sizeof data));
	g_assert_true(output_core_pump_once(rf.core));

	rf.core->transfer_pending = TRUE;
	g_assert_cmpint(output_core_output_time(rf.core), ==, -2);
	g_assert_cmpint(rf.calls, ==, RETRY_ATTEMPTS);
	g_assert_true(output_core_failed(rf.core));
	rf.core->transfer_pending = FALSE;

	output_core_stop(rf.core);
	output_core_destroy(rf.core);
}

/* Completion requires the device to have consumed the audio: a paused or
   unmeasurable sink keeps the pipeline playing. */
static void test_playing_requires_consumed_audio(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);
	output_core_write(f->core, data, sizeof(data));
	g_assert_true(output_core_playing(f->core));
	drain(f);
	g_assert_false(output_core_playing(f->core));

	f->device_buffer = -1;
	g_assert_true(output_core_playing(f->core));

	output_core_pause(f->core, TRUE);
	g_assert_true(output_core_pump_once(f->core));
	g_assert_true(output_core_playing(f->core));
	output_core_pause(f->core, FALSE);
	g_assert_true(output_core_pump_once(f->core));
	g_assert_true(output_core_playing(f->core));

	f->device_buffer = 0;
	g_assert_false(output_core_playing(f->core));

	fixture_free(f);
}

/* The exhausted-retry fallback keeps the completion invariant of an
   accepted sample: with a transfer in flight, ring bytes or an unknown
   device estimate outstanding, the stored position stays below the
   written clock instead of converging into EOF. */
static void test_output_time_stored_fallback_holds_position(void)
{
	Fixture *f = fixture_new();
	char tail[176];

	memset(tail, 0x5a, sizeof tail);
	fixture_start(f, 4096, 0, 0, 512, FALSE);
	output_core_set_prebuffer(f->core, FALSE);
	output_core_flush(f->core, 1000, FALSE, TRUE, TRUE);
	g_assert_cmpint(output_core_written_time(f->core), ==, 1000);
	g_assert_true(output_core_write(f->core, tail, sizeof tail));

	f->core->transfer_pending = TRUE;
	f->device_buffer = 176400;
	g_assert_cmpint(output_core_output_time(f->core), ==, 999);
	f->device_buffer = -1;
	g_assert_cmpint(output_core_output_time(f->core), ==, 999);

	/* Paused before the first accepted sample: the ring tail alone
	   keeps the fallback below the written clock. */
	f->core->transfer_pending = FALSE;
	g_assert_cmpint(output_core_output_time(f->core), ==, 999);
	g_assert_true(output_core_playing(f->core));

	fixture_free(f);
}

/* A gone-for-good device with nothing outstanding has lost the queued
   audio: the failure publishes instead of stalling the drain forever. */
static void test_device_gone_publishes_failure(void)
{
	Fixture *f = fixture_new();
	char data[512];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 512, FALSE);
	output_core_set_prebuffer(f->core, FALSE);
	g_assert_true(output_core_write(f->core, data, sizeof data));

	f->device_buffer = OUTPUT_CORE_DEVICE_GONE;
	g_assert_true(output_core_playing(f->core));
	g_assert_false(output_core_failed(f->core));

	drain(f);
	g_assert_false(output_core_playing(f->core));
	g_assert_true(output_core_failed(f->core));
	g_assert_cmpint(output_core_output_time(f->core), ==, -2);

	fixture_free(f);
}

static output_core *stop_probe_core;

static void stop_probe_publishes_failure(void)
{
	output_core_fail(stop_probe_core);
}
static void test_stop_preserves_published_failure(void)
{
	Fixture *f = fixture_new();
	char data[16];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);
	output_core_write(f->core, data, sizeof(data));

	stop_probe_core = f->core;
	output_core_stop_probe = stop_probe_publishes_failure;
	output_core_stop(f->core);
	output_core_stop_probe = NULL;
	stop_probe_core = NULL;

	g_assert_true(output_core_failed(f->core));
	g_assert_false(output_core_is_going(f->core));

	fixture_free(f);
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
	g_test_add_func("/output-core/device-gone-publishes-failure",
			test_device_gone_publishes_failure);
	g_test_add_func("/output-core/fail-publication-visible",
			test_fail_publication_visible);
	g_test_add_func("/output-core/output-time-blocked-write-snapshot",
			test_output_time_blocked_write_snapshot);
	g_test_add_func("/output-core/output-time-blocked-device-write-bounded",
			test_output_time_blocked_device_write_bounded);
	g_test_add_func("/output-core/output-time-unknown-delay-freezes",
			test_output_time_unknown_delay_freezes);
	g_test_add_func("/output-core/output-time-failure-during-query",
			test_output_time_failure_during_query);
	g_test_add_func("/output-core/output-time-entry-failure",
			test_output_time_entry_failure);
	g_test_add_func("/output-core/output-time-exhausted-retry-failure",
			test_output_time_exhausted_retry_failure);
	g_test_add_func("/output-core/output-time-stored-fallback-holds-position",
			test_output_time_stored_fallback_holds_position);
	g_test_add_func("/output-core/playing-requires-consumed-audio",
			test_playing_requires_consumed_audio);
	g_test_add_func("/output-core/stop-preserves-published-failure",
			test_stop_preserves_published_failure);

	return g_test_run();
}
