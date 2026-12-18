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
	result = g_test_run();
	g_test_dbus_down(bus);
	g_clear_object(&bus);
	return result;
}
