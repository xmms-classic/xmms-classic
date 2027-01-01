#ifndef OUTPUT_NOTIFY_TESTS_H
#define OUTPUT_NOTIFY_TESTS_H

typedef struct
{
	output_core *core;
	int calls;
} NotifyProbe;

static void notify_probe_cb(void *ctx)
{
	NotifyProbe *probe = ctx;

	probe->calls++;
	if (probe->core)
		g_assert_cmpint(output_core_used(probe->core), >=, 0);
}

static void test_notify_producer_events(void)
{
	Fixture *f = fixture_new();
	NotifyProbe probe = { f->core, 0 };
	char data[100] = { 0 };
	int before;

	fixture_start(f, 1024, 0, 0, 20, FALSE);
	output_core_set_prebuffer(f->core, FALSE);
	output_core_set_notify(f->core, notify_probe_cb, &probe);

	g_assert_true(output_core_write(f->core, data, sizeof data));
	before = probe.calls;
	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpint(probe.calls, >, before);

	before = probe.calls;
	output_core_pause(f->core, TRUE);
	g_assert_cmpint(probe.calls, >, before);
	before = probe.calls;
	g_assert_true(output_core_pump_once(f->core));
	g_assert_cmpint(probe.calls, >, before);

	before = probe.calls;
	output_core_flush(f->core, 0, FALSE, TRUE, TRUE);
	g_assert_cmpint(probe.calls, >, before);

	before = probe.calls;
	output_core_set_prebuffer(f->core, TRUE);
	g_assert_cmpint(probe.calls, >, before);

	before = probe.calls;
	output_core_fail(f->core);
	g_assert_cmpint(probe.calls, >, before);
	before = probe.calls;
	output_core_stop(f->core);
	g_assert_cmpint(probe.calls, >, before);

	output_core_set_notify(f->core, NULL, NULL);
	before = probe.calls;
	output_core_set_prebuffer(f->core, FALSE);
	g_assert_cmpint(probe.calls, ==, before);

	output_core_destroy(f->core);
	g_byte_array_free(f->written, TRUE);
	g_string_free(f->log, TRUE);
	g_free(f);
}

#endif
