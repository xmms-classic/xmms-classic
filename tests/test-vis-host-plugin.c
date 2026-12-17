/*  XMMS - Cross-platform multimedia player
 *
 *  Shared vis client descriptor rules: a module the player core scan
 *  accepts, the vis client host accepts, and vice versa. Both sides go
 *  through libxmms/visclient.c, and these tests pin that seam.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>

#include "vis/vis_host.h"

#ifndef VIS_FIXTURE
#define VIS_FIXTURE "fixture-vis-client.so"
#endif

#ifndef VIS_INVALID_FIXTURE
#define VIS_INVALID_FIXTURE "fixture-vis-client-invalid.so"
#endif

#ifndef VIS_NOSYM_FIXTURE
#define VIS_NOSYM_FIXTURE "fixture-vis-client-nosym.so"
#endif

static void assert_rejected(const gchar *path)
{
	GError *error = NULL;
	VisHostPlugin *plugin = vis_host_plugin_open(path, &error);

	g_assert_null(plugin);
	g_assert_nonnull(error);
	g_clear_error(&error);
}

static void test_opens_the_fixture_module(void)
{
	GError *error = NULL;
	VisHostPlugin *plugin = vis_host_plugin_open(VIS_FIXTURE, &error);
	const XmmsVisClient *info;

	g_assert_no_error(error);
	g_assert_nonnull(plugin);
	info = vis_host_plugin_info(plugin);
	g_assert_nonnull(info);
	g_assert_cmpuint(info->abi_version, ==, XMMS_VIS_CLIENT_ABI_VERSION);
	g_assert_cmpstr(info->name, ==, "Vis Fixture");
	g_assert_cmpstr(info->description, ==, "Protocol fixture visualizer");
	g_assert_true(info->init && info->cleanup && info->render);
	g_assert_true(xmms_vis_client_has_configure(info));
	g_assert_true(xmms_vis_client_has_about(info));
	g_assert_true(xmms_vis_client_show_configure(info));
	g_assert_true(xmms_vis_client_show_about(info));
	vis_host_plugin_close(plugin);
}

static void test_rejects_an_invalid_descriptor(void)
{
	assert_rejected(VIS_INVALID_FIXTURE);
}

static void test_rejects_a_missing_descriptor_symbol(void)
{
	assert_rejected(VIS_NOSYM_FIXTURE);
}

static void test_rejects_a_module_that_fails_to_open(void)
{
	assert_rejected("/nonexistent/libnothing.so");
}

static void test_descriptor_rules(void)
{
	XmmsVisClient info = { 0 };
	const gchar *text = "x";

	g_assert_false(xmms_vis_client_descriptor_valid(NULL));

	/* A fully valid descriptor: correct ABI, complete struct, text
	 * fields, a nonempty wants mask, in-range channels, callbacks. */
	info.abi_version = XMMS_VIS_CLIENT_ABI_VERSION;
	info.size = sizeof (info);
	info.name = text;
	info.description = text;
	info.wants = XMMS_VIS_CLIENT_WANT_PCM;
	info.pcm_channels = 1;
	info.init = (gpointer) text;
	info.cleanup = (gpointer) text;
	info.render = (gpointer) text;
	g_assert_true(xmms_vis_client_descriptor_valid(&info));

	info.abi_version = XMMS_VIS_CLIENT_ABI_VERSION + 1;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.abi_version = XMMS_VIS_CLIENT_ABI_VERSION;

	info.size = 0;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.size = sizeof (info);

	info.name = NULL;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.name = text;

	info.description = NULL;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.description = text;

	info.wants = 0;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.wants = XMMS_VIS_CLIENT_WANT_PCM | 0x40;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.wants = XMMS_VIS_CLIENT_WANT_PCM | XMMS_VIS_CLIENT_WANT_FREQ;

	info.pcm_channels = 0;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.pcm_channels = 3;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.pcm_channels = 1;

	info.wants = XMMS_VIS_CLIENT_WANT_PCM;
	info.freq_channels = 0;
	g_assert_true(xmms_vis_client_descriptor_valid(&info));
	info.freq_channels = 3;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.freq_channels = 2;

	info.wants = XMMS_VIS_CLIENT_WANT_PCM | XMMS_VIS_CLIENT_WANT_FREQ;
	info.freq_channels = 1;
	g_assert_true(xmms_vis_client_descriptor_valid(&info));
	info.freq_channels = 0;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.freq_channels = 2;
	g_assert_true(xmms_vis_client_descriptor_valid(&info));

	info.init = NULL;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.init = (gpointer) text;

	info.cleanup = NULL;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.cleanup = (gpointer) text;

	info.render = NULL;
	g_assert_false(xmms_vis_client_descriptor_valid(&info));
	info.render = (gpointer) text;

	info.configure = (gpointer) text;
	info.about = (gpointer) text;
	g_assert_true(xmms_vis_client_has_configure(&info));
	g_assert_true(xmms_vis_client_has_about(&info));
	info.configure = NULL;
	info.about = NULL;
	g_assert_false(xmms_vis_client_has_configure(&info));
	g_assert_false(xmms_vis_client_has_about(&info));
	g_assert_false(xmms_vis_client_show_configure(&info));
	g_assert_false(xmms_vis_client_show_about(&info));
	info.size = G_STRUCT_OFFSET(XmmsVisClient, configure);
	info.configure = (gpointer) text;
	info.about = (gpointer) text;
	g_assert_false(xmms_vis_client_has_configure(&info));
	g_assert_false(xmms_vis_client_has_about(&info));
	info.size = sizeof (info);
	g_assert_true(xmms_vis_client_descriptor_valid(&info));

	info.icon_path = text;
	info.app_id = text;
	g_assert_cmpstr(xmms_vis_client_icon_path(&info), ==, text);
	g_assert_cmpstr(xmms_vis_client_app_id(&info), ==, text);
	info.size = G_STRUCT_OFFSET(XmmsVisClient, icon_path);
	g_assert_null(xmms_vis_client_icon_path(&info));
	g_assert_null(xmms_vis_client_app_id(&info));
	info.size = sizeof (info);
	g_assert_cmpstr(xmms_vis_client_icon_path(&info), ==, text);
	g_assert_cmpstr(xmms_vis_client_app_id(&info), ==, text);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-plugin/opens-fixture",
			test_opens_the_fixture_module);
	g_test_add_func("/vis-host-plugin/rejects-invalid-descriptor",
			test_rejects_an_invalid_descriptor);
	g_test_add_func("/vis-host-plugin/rejects-missing-symbol",
			test_rejects_a_missing_descriptor_symbol);
	g_test_add_func("/vis-host-plugin/rejects-unopenable",
			test_rejects_a_module_that_fails_to_open);
	g_test_add_func("/vis-host-plugin/descriptor-rules",
			test_descriptor_rules);
	return g_test_run();
}
