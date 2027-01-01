#include "output-core-fixture.h"
#include "output-event-tests.h"
#include "output-notify-tests.h"
static void test_written_time(void)
{
	Fixture *f = fixture_new();
	char data[176400];

	memset(data, 0, sizeof(data));
	fixture_start(f, 200000, 1000, 0, 8192, FALSE);

	g_assert_cmpint(output_core_written_time(f->core), ==, 0);
	g_assert_true(output_core_write(f->core, data, sizeof(data)));
	g_assert_cmpint(output_core_written_time(f->core), ==, 1000);

	fixture_free(f);
}

static void test_output_time(void)
{
	Fixture *f = fixture_new();

	fixture_start(f, 4096, 1024, 0, 512, FALSE);
	output_core_flush_apply(f->core, 500, 0, FALSE, FALSE);
	f->core->output_bytes = 2 * 176400;
	f->device_buffer = 176400;

	g_assert_cmpint(output_core_output_time(f->core), ==, 1500);

	f->device_buffer = 176400 * 2;
	g_assert_cmpint(output_core_output_time(f->core), ==, 500);

	fixture_free(f);
}

static void test_format_change_accounting(void)
{
	Fixture *f = fixture_new();

	fixture_start(f, 4096, 1024, 0, 512, FALSE);
	f->core->output_bytes = 176400;
	output_core_note_format_change(f->core);

	g_assert_cmpint(output_core_output_time_offset(f->core), ==, 1000);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, 0);

	fixture_free(f);
}

static void test_ring_used_free_and_wrap(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 100, 0, 0, 1000, FALSE);
	output_core_set_prebuffer(f->core, FALSE);

	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpint(output_core_free(f->core), ==, 99);

	output_core_write(f->core, data, 70);
	g_assert_cmpint(output_core_used(f->core), ==, 70);
	g_assert_cmpint(output_core_free(f->core), ==, 29);
	g_assert_cmpint(output_core_playing(f->core), ==, TRUE);

	drain(f);
	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, 70);

	output_core_write(f->core, data, 60);
	g_assert_cmpint(output_core_used(f->core), ==, 60);
	g_assert_cmpint(output_core_free(f->core), ==, 39);

	drain(f);
	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, 130);

	fixture_free(f);
}

static void test_ring_reserve(void)
{
	Fixture *f = fixture_new();

	fixture_start(f, 100, 50, 10, 10, FALSE);
	output_core_set_prebuffer(f->core, FALSE);

	g_assert_cmpint(output_core_free(f->core), ==, 89);

	fixture_free(f);
}

static void test_remove_prebuffer(void)
{
	Fixture *f = fixture_new();

	fixture_start(f, 100, 50, 0, 10, FALSE);

	g_assert_true(output_core_is_prebuffering(f->core));
	output_core_free(f->core);
	g_assert_true(output_core_is_prebuffering(f->core));
	output_core_free(f->core);
	g_assert_false(output_core_is_prebuffering(f->core));

	fixture_free(f);
}

static void test_prebuffer_gates_writes(void)
{
	Fixture *f = fixture_new();
	char data[60];

	memset(data, 0, sizeof(data));
	fixture_start(f, 100, 50, 0, 10, FALSE);

	output_core_write(f->core, data, 40);
	g_assert_false(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 0);
	g_assert_true(output_core_is_prebuffering(f->core));

	output_core_write(f->core, data, 20);
	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 10);
	g_assert_false(output_core_is_prebuffering(f->core));

	fixture_free(f);
}

static void check_prebuffer_release(int bytes)
{
	Fixture *f = fixture_new();
	char data[8192];

	memset(data, 0x5a, bytes);
	fixture_start(f, 16384, 8192, 0, 512, FALSE);
	output_core_set_effects(f->core, NULL, NULL);

	g_assert_true(output_core_write(f->core, data, bytes));
	g_assert_false(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 0);
	output_core_free(f->core);
	output_core_free(f->core);
	g_assert_false(output_core_is_prebuffering(f->core));
	drain(f);
	g_assert_cmpuint(f->written->len, ==, bytes);
	g_assert_cmpmem(f->written->data, bytes, data, bytes);

	fixture_free(f);
}

static void test_prebuffer_release_eof(void)
{
	check_prebuffer_release(2048);
	check_prebuffer_release(8192);
}

static void check_prebuffer_transition(int bytes)
{
	Fixture *f = fixture_new();
	char old_data[8192];
	char new_data[512];

	memset(old_data, 0x33, bytes);
	memset(new_data, 0x44, sizeof new_data);
	fixture_start(f, 16384, 8192, 0, 512, FALSE);

	g_assert_true(output_core_write(f->core, old_data, bytes));
	g_assert_false(output_core_pump_once(f->core));
	output_core_free(f->core);
	output_core_free(f->core);
	drain(f);
	g_assert_cmpuint(f->written->len, ==, bytes);

	output_core_flush(f->core, 0, FALSE, TRUE, TRUE);
	g_assert_true(output_core_is_prebuffering(f->core));
	f->effect_format = fmt16(22050, 2);
	g_assert_true(output_core_write(f->core, new_data, sizeof new_data));
	g_assert_cmpint(f->reopen_calls, ==, 1);
	g_assert_false(output_core_pump_once(f->core));
	output_core_free(f->core);
	output_core_free(f->core);
	drain(f);
	g_assert_cmpuint(f->written->len, ==, bytes + sizeof new_data);

	fixture_free(f);
}

static void test_prebuffer_release_transition(void)
{
	check_prebuffer_transition(2048);
	check_prebuffer_transition(8192);
}

static void test_write_and_drain(void)
{
	Fixture *f = fixture_new();
	char data[250];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);

	output_core_write(f->core, data, sizeof(data));

	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 100);
	g_assert_cmpint(output_core_used(f->core), ==, 150);

	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 200);

	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 250);
	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, 250);
	g_assert_cmpstr(f->log->str, ==,
			"process write write write drain ");

	fixture_free(f);
}

static void test_pause_and_unpause(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);

	output_core_write(f->core, data, sizeof(data));
	drain(f);
	g_assert_cmpuint(f->written->len, ==, 100);
	g_string_truncate(f->log, 0);

	output_core_pause(f->core, TRUE);
	output_core_write(f->core, data, sizeof(data));
	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpuint(f->written->len, ==, 100);
	g_assert_true(output_core_is_paused(f->core));
	{
		gboolean paused_last =
			g_str_has_suffix(f->log->str, "pause ");

		g_assert_true(paused_last);
	}

	output_core_pause(f->core, FALSE);
	g_assert_true(output_core_pump_once(f->core));
	g_assert_false(output_core_is_paused(f->core));
	g_assert_cmpuint(f->written->len, ==, 200);

	fixture_free(f);
}

static void test_flush(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);

	output_core_write(f->core, data, sizeof(data));
	output_core_flush(f->core, 500, TRUE, TRUE, TRUE);
	g_assert_true(output_core_flush_pending(f->core));

	g_assert_true(output_core_pump_once(f->core));
	g_assert_false(output_core_flush_pending(f->core));
	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpint(output_core_written_time(f->core), ==, 500);
	g_assert_cmpint(output_core_output_time_offset(f->core), ==, 500);
	{
		gboolean flushed_first =
			g_str_has_prefix(f->log->str, "process flush ");

		g_assert_true(flushed_first);
	}

	output_core_write(f->core, data, sizeof(data));
	output_core_flush(f->core, 250, FALSE, TRUE, FALSE);
	g_assert_false(output_core_flush_pending(f->core));
	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpint(output_core_output_time_offset(f->core), ==, 250);

	fixture_free(f);
}

static void test_reopen_before_process(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);
	f->effect_format = fmt16(22050, 2);

	output_core_write(f->core, data, sizeof(data));

	g_assert_cmpint(f->reopen_calls, ==, 1);
	g_assert_cmpint(f->process_calls, ==, 1);
	g_assert_cmpstr(f->log->str, ==, "reopen process ");

	drain(f);
	g_assert_cmpstr(f->log->str, ==, "reopen process write drain ");

	fixture_free(f);
}

static void test_reopen_failure_stops_writing(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 0, 0, 100, FALSE);
	f->effect_format = fmt16(22050, 2);
	f->reopen_ok = FALSE;

	g_assert_false(output_core_write(f->core, data, sizeof(data)));
	g_assert_false(output_core_is_going(f->core));
	g_assert_true(output_core_failed(f->core));
	g_assert_cmpint(output_core_used(f->core), ==, 0);

	fixture_free(f);
}

static void test_start_returns_success_and_stop_closes(void)
{
	Fixture *f = fixture_new();

	fixture_start(f, 4096, 0, 0, 100, FALSE);
	output_core_stop(f->core);
	g_assert_cmpint(f->close_calls, ==, 1);
	{
		gboolean closed_last =
			g_str_has_suffix(f->log->str, "close ");

		g_assert_true(closed_last);
	}

	fixture_free(f);
}

static void test_realtime_write(void)
{
	Fixture *f = fixture_new();
	char data[100];

	memset(data, 0, sizeof(data));
	fixture_start(f, 4096, 1024, 0, 512, TRUE);

	g_assert_true(output_core_write(f->core, data, sizeof(data)));
	g_assert_cmpint(f->process_calls, ==, 1);
	g_assert_cmpint(f->reopen_calls, ==, 0);
	g_assert_cmpuint(f->written->len, ==, sizeof(data));
	g_assert_cmpint(output_core_used(f->core), ==, 0);
	g_assert_cmpuint(output_core_output_bytes(f->core), ==, sizeof(data));

	fixture_free(f);
}

typedef struct
{
	gint pause_calls;
	gint unpause_calls;
	gint unpause_entered;
	gint release_unpause;
} ThreadedPause;

static int threaded_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	(void) buf;
	return len;
}

static void threaded_pause_begin(void *ctx)
{
	ThreadedPause *t = ctx;

	g_atomic_int_inc(&t->pause_calls);
}

static void threaded_unpause(void *ctx)
{
	ThreadedPause *t = ctx;

	g_atomic_int_set(&t->unpause_entered, TRUE);
	while (!g_atomic_int_get(&t->release_unpause))
		g_usleep(1000);
	g_atomic_int_inc(&t->unpause_calls);
}

static const OutputCoreOps threaded_ops = {
	.write_chunk = threaded_write_chunk,
	.pause_begin = threaded_pause_begin,
	.unpause = threaded_unpause,
};

static gboolean wait_for_paused(output_core *core, gboolean paused)
{
	int i;

	for (i = 0; i < 2000; i++)
	{
		if (output_core_is_paused(core) == paused)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static gboolean wait_for_flag(gint *flag)
{
	int i;

	for (i = 0; i < 2000; i++)
	{
		if (g_atomic_int_get(flag))
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static void test_threaded_pause_transition(void)
{
	ThreadedPause t = { 0 };
	OutputCoreFormat fmt = fmt16(44100, 2);
	char data[64];
	output_core *core;
	gint pause_calls;
	gint unpause_calls;

	memset(data, 0, sizeof(data));
	core = output_core_new(&threaded_ops, &t);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, TRUE));
	g_assert_true(output_core_write(core, data, sizeof(data)));

	output_core_pause(core, TRUE);
	g_assert_true(wait_for_flag(&t.pause_calls));
	g_assert_true(output_core_is_paused(core));
	pause_calls = g_atomic_int_get(&t.pause_calls);
	g_assert_cmpint(pause_calls, ==, 1);

	output_core_pause(core, FALSE);
	g_assert_true(wait_for_flag(&t.unpause_entered));
	g_assert_true(output_core_is_paused(core));
	g_assert_true(output_core_unpause_pending(core));
	g_assert_true(output_core_playing(core));
	g_atomic_int_set(&t.release_unpause, TRUE);
	g_assert_true(wait_for_paused(core, FALSE));
	g_assert_false(output_core_unpause_pending(core));
	unpause_calls = g_atomic_int_get(&t.unpause_calls);
	g_assert_cmpint(unpause_calls, ==, 1);

	output_core_stop(core);
	output_core_destroy(core);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/output-core/wait-writable-indefinite", test_wait_writable_indefinite);
	g_test_add_func("/output-core/event-wait-controls", test_event_wait_controls);
	g_test_add_func("/output-core/notify-producer-events", test_notify_producer_events);
	g_test_add_func("/output-core/prebuffer-release-wakes-worker", test_prebuffer_release_wakes_worker);
	g_test_add_func("/output-core/stopped-or-failed-core-skips-wait", test_stopped_or_failed_core_skips_wait);
	g_test_add_func("/output-core/notify-self-unregistration", test_notify_self_unregistration);
	g_test_add_func("/output-core/written-time", test_written_time);
	g_test_add_func("/output-core/output-time", test_output_time);
	g_test_add_func("/output-core/format-change-accounting", test_format_change_accounting);
	g_test_add_func("/output-core/ring-used-free-and-wrap", test_ring_used_free_and_wrap);
	g_test_add_func("/output-core/ring-reserve", test_ring_reserve);
	g_test_add_func("/output-core/remove-pre-buffer", test_remove_prebuffer);
	g_test_add_func("/output-core/prebuffer-gates-writes", test_prebuffer_gates_writes);
	g_test_add_func("/output-core/prebuffer-release-eof", test_prebuffer_release_eof);
	g_test_add_func("/output-core/prebuffer-release-transition", test_prebuffer_release_transition);
	g_test_add_func("/output-core/write-and-drain", test_write_and_drain);
	g_test_add_func("/output-core/pause-and-unpause", test_pause_and_unpause);
	g_test_add_func("/output-core/flush", test_flush);
	g_test_add_func("/output-core/reopen-before-process", test_reopen_before_process);
	g_test_add_func("/output-core/reopen-failure-stops-writing", test_reopen_failure_stops_writing);
	g_test_add_func("/output-core/start-stop-contract", test_start_returns_success_and_stop_closes);
	g_test_add_func("/output-core/threaded-pause-transition", test_threaded_pause_transition);
	g_test_add_func("/output-core/realtime-write", test_realtime_write);

	return g_test_run();
}
