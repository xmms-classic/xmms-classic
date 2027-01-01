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

#
typedef struct
{
	output_core *core;
	int calls;
} SelfUnregisterProbe;

static void notify_self_unregister_cb(void *ctx)
{
	SelfUnregisterProbe *probe = ctx;

	probe->calls++;
	output_core_set_notify(probe->core, NULL, NULL);
}

static void test_notify_self_unregistration_body(void)
{
	Fixture *f = fixture_new();
	SelfUnregisterProbe probe = { f->core, 0 };

	fixture_start(f, 1024, 0, 0, 20, FALSE);
	output_core_set_prebuffer(f->core, FALSE);
	output_core_set_notify(f->core, notify_self_unregister_cb, &probe);
	output_core_pause(f->core, TRUE);
	g_assert_cmpint(probe.calls, ==, 1);
	output_core_pause(f->core, FALSE);
	g_assert_cmpint(probe.calls, ==, 1);
	fixture_free(f);
}

static void test_notify_self_unregistration(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 2 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_passed();
		return;
	}

	test_notify_self_unregistration_body();
}

#endif
