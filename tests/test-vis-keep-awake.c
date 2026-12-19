/*  XMMS - Cross-platform multimedia player
 *
 *  The vis host's screen-awake helper: layered D-Bus inhibition for
 *  fullscreen visualizations, exercised against mock desktop services
 *  on a private test bus.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>

#include "vis/vis_keep_awake.h"
#include "vis-mock-service.h"

static void assert_service_int(const gint *field, gint expected)
{
	gint actual = g_atomic_int_get(field);

	g_assert_cmpint(actual, ==, expected);
}

static void test_screensaver_backend(void)
{
	VisMockService service;
	VisKeepAwake *keep_awake;

	vis_mock_service_start(&service, VIS_MOCK_SCREENSAVER);
	if (!vis_mock_service_running(&service))
	{
		g_test_skip("could not start mock ScreenSaver service");
		vis_mock_service_stop(&service);
		return;
	}
	keep_awake = vis_keep_awake_new();
	vis_keep_awake_set_active(keep_awake, TRUE);
	assert_service_int(&service.inhibit_calls, 1);
	vis_keep_awake_set_active(keep_awake, TRUE);
	assert_service_int(&service.inhibit_calls, 1);
	vis_keep_awake_set_active(keep_awake, FALSE);
	assert_service_int(&service.uninhibit_calls, 1);
	assert_service_int(&service.last_cookie, 42);
	vis_keep_awake_free(keep_awake);
	vis_mock_service_stop(&service);
}

static void test_gnome_backend(void)
{
	VisMockService service;
	VisKeepAwake *keep_awake;

	vis_mock_service_start(&service, VIS_MOCK_GNOME);
	if (!vis_mock_service_running(&service))
	{
		g_test_skip("could not start mock SessionManager service");
		vis_mock_service_stop(&service);
		return;
	}
	keep_awake = vis_keep_awake_new();
	vis_keep_awake_set_active(keep_awake, TRUE);
	assert_service_int(&service.inhibit_calls, 1);
	vis_keep_awake_set_active(keep_awake, FALSE);
	assert_service_int(&service.uninhibit_calls, 1);
	assert_service_int(&service.last_cookie, 77);
	vis_keep_awake_free(keep_awake);
	vis_mock_service_stop(&service);
}

static void test_portal_backend(void)
{
	VisMockService service;
	VisKeepAwake *keep_awake;

	vis_mock_service_start(&service, VIS_MOCK_PORTAL);
	if (!vis_mock_service_running(&service))
	{
		g_test_skip("could not start mock portal service");
		vis_mock_service_stop(&service);
		return;
	}
	keep_awake = vis_keep_awake_new();
	vis_keep_awake_set_active(keep_awake, TRUE);
	g_assert_true(vis_mock_pump_int(&service.response_sent, 1));
	assert_service_int(&service.inhibit_calls, 1);
	vis_mock_pump_main(100);
	assert_service_int(&service.close_calls, 0);
	vis_keep_awake_set_active(keep_awake, FALSE);
	g_assert_true(vis_mock_pump_int(&service.close_calls, 1));
	vis_keep_awake_free(keep_awake);
	vis_mock_service_stop(&service);
}

static void test_portal_backend_without_session(void)
{
	VisMockService service;
	VisKeepAwake *keep_awake;

	vis_mock_service_start(&service, VIS_MOCK_PORTAL_NO_SESSION);
	if (!vis_mock_service_running(&service))
	{
		g_test_skip("could not start mock portal service");
		vis_mock_service_stop(&service);
		return;
	}
	keep_awake = vis_keep_awake_new();
	vis_keep_awake_set_active(keep_awake, TRUE);
	g_assert_true(vis_mock_pump_int(&service.response_sent, 1));
	assert_service_int(&service.inhibit_calls, 1);
	vis_mock_pump_main(100);
	assert_service_int(&service.close_calls, 0);
	vis_keep_awake_set_active(keep_awake, FALSE);
	g_assert_true(vis_mock_pump_int(&service.close_calls, 1));
	vis_keep_awake_free(keep_awake);
	vis_mock_service_stop(&service);
}

static void test_portal_timeout_falls_back(void)
{
	VisMockService portal;
	VisMockService screensaver;
	VisKeepAwake *keep_awake;

	vis_mock_service_start(&screensaver, VIS_MOCK_SCREENSAVER);
	vis_mock_service_start(&portal, VIS_MOCK_PORTAL_SILENT);
	if (!vis_mock_service_running(&portal) ||
	    !vis_mock_service_running(&screensaver))
	{
		g_test_skip("could not start mock services");
		vis_mock_service_stop(&portal);
		vis_mock_service_stop(&screensaver);
		return;
	}
	keep_awake = vis_keep_awake_new();
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*idle-inhibit portal did not answer*");
	vis_keep_awake_set_active(keep_awake, TRUE);
	assert_service_int(&portal.inhibit_calls, 1);
	/* The keep-awake portal response timeout is 3 s; pump past it. */
	vis_mock_pump_main(4200);
	assert_service_int(&screensaver.inhibit_calls, 1);
	g_test_assert_expected_messages();
	vis_keep_awake_set_active(keep_awake, FALSE);
	assert_service_int(&screensaver.uninhibit_calls, 1);
	assert_service_int(&screensaver.last_cookie, 42);
	vis_keep_awake_free(keep_awake);
	vis_mock_service_stop(&portal);
	vis_mock_service_stop(&screensaver);
}

int main(int argc, char **argv)
{
	GTestDBus *bus;
	g_autofree gchar *dbus_daemon = NULL;
	gint result;

	g_test_init(&argc, &argv, NULL);
	dbus_daemon = g_find_program_in_path("dbus-daemon");
	if (!dbus_daemon)
	{
		g_test_skip("dbus-daemon is not installed");
		return g_test_run();
	}
	bus = g_test_dbus_new(G_TEST_DBUS_NONE);
	g_test_dbus_up(bus);
	g_test_add_func("/vis-keep-awake/screensaver",
			test_screensaver_backend);
	g_test_add_func("/vis-keep-awake/gnome-session",
			test_gnome_backend);
	g_test_add_func("/vis-keep-awake/portal", test_portal_backend);
	g_test_add_func("/vis-keep-awake/portal-without-session",
			test_portal_backend_without_session);
	g_test_add_func("/vis-keep-awake/portal-timeout-falls-back",
			test_portal_timeout_falls_back);
	result = g_test_run();
	g_test_dbus_down(bus);
	g_clear_object(&bus);
	return result;
}
