/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <locale.h>
#include <string.h>

#include "plugin-config-save-support.h"
#include "libxmms/work.h"
#include "xmms/plugin.h"

static const gchar *optional_path;

static const gchar alsa_config[] =
	"[xmms]\n"
	"outputplugin=libALSA.so\n"
	"enabled_eplugins=libecho.so\n"
	"[unknown]\n"
	"keep=value\n"
	"[ALSA]\n"
	"pcm_device=old\n"
	"mixer_device=OldMix\n"
	"mixer_card=7\n"
	"buffer_time=500\n"
	"period_time=50\n"
	"thread_buffer_time=3000\n"
	"soft_volume=FALSE\n"
	"volume_left=73\n"
	"volume_right=41\n"
	"debug=FALSE\n";

static void test_alsa_save(void)
{
	GModule *module;
	gpointer info = NULL;
	OutputPlugin *plugin;
	GtkWidget *window;
	gchar *contents;

	plugin_config_reset(alsa_config);
	module = plugin_open(optional_path, "get_oplugin_info", &info);
	plugin = ((OutputPlugin *(*)(void)) info)();
	plugin->init();
	plugin->configure();
	window = plugin_find_title("ALSA Driver configuration");
	g_assert_nonnull(window);
	gtk_editable_set_text(GTK_EDITABLE(plugin_required(
		window, "alsa-pcm-device")), "hw:private");
	gtk_editable_set_text(GTK_EDITABLE(plugin_required(
		window, "alsa-mixer-device")), "PrivateMix");
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(plugin_required(
		window, "alsa-buffer-time")), 600);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(plugin_required(
		window, "alsa-period-time")), 60);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(plugin_required(
		window, "alsa-thread-buffer-time")), 3200);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(plugin_required(
		window, "alsa-soft-volume")), TRUE);
	plugin_config_interleave("libdisk_writer.so");
	plugin_click(window, "alsa-ok");
	g_assert_null(plugin_find_title("ALSA Driver configuration"));
	plugin_config_assert_string("ALSA", "pcm_device", "hw:private");
	plugin_config_assert_string("ALSA", "mixer_device", "PrivateMix");
	plugin_config_assert_string("ALSA", "buffer_time", "600");
	plugin_config_assert_string("ALSA", "period_time", "60");
	plugin_config_assert_string("ALSA", "thread_buffer_time", "3200");
	plugin_config_assert_string("ALSA", "soft_volume", "TRUE");
	plugin_config_assert_string("ALSA", "volume_left", "73");
	plugin_config_assert_string("ALSA", "volume_right", "41");
	plugin_config_assert_string("ALSA", "debug", "FALSE");
	plugin_config_assert_interleaved("libdisk_writer.so");

	contents = plugin_config_contents();
	g_assert_cmpint(g_chmod(plugin_save_dir, 0500), ==, 0);
	plugin->configure();
	window = plugin_find_title("ALSA Driver configuration");
	g_assert_nonnull(window);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(plugin_required(
		window, "alsa-buffer-time")), 700);
	plugin_click(window, "alsa-ok");
	g_assert_cmpint(g_chmod(plugin_save_dir, 0700), ==, 0);
	plugin_config_assert_contents(contents);
	g_free(contents);

	plugin->init();
	plugin->configure();
	window = plugin_find_title("ALSA Driver configuration");
	g_assert_nonnull(window);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(plugin_required(
		window, "alsa-pcm-device"))), ==, "hw:private");
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(plugin_required(
		window, "alsa-mixer-device"))), ==, "PrivateMix");
	g_assert_cmpint(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(
		plugin_required(window, "alsa-buffer-time"))), ==, 600);
	g_assert_cmpint(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(
		plugin_required(window, "alsa-period-time"))), ==, 60);
	g_assert_cmpint(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(
		plugin_required(window, "alsa-thread-buffer-time"))), ==,
		3200);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(
		plugin_required(window, "alsa-soft-volume"))));
	gtk_window_destroy(GTK_WINDOW(window));
	plugin_test_pump();
	xmms_work_shutdown_all();
	plugin_config_assert_interleaved("libdisk_writer.so");
	plugin_close(module);
}

static const gchar opengl_config[] =
	"[xmms]\n"
	"outputplugin=libdisk_writer.so\n"
	"enabled_vplugins=libogl_spectrum.so\n"
	"[unknown]\n"
	"keep=value\n"
	"[OpenGL Spectrum]\n"
	"tdfx_fullscreen=FALSE\n";

static void test_opengl_spectrum_save(void)
{
	GModule *module;
	gpointer info = NULL;
	VisPlugin *plugin;
	GtkWidget *window;
	gchar *contents;

	plugin_config_reset(opengl_config);
	module = plugin_open(optional_path, "get_vplugin_info", &info);
	plugin = ((VisPlugin *(*)(void)) info)();
	plugin->configure();
	window = plugin_find_window("opengl-spectrum-configure");
	g_assert_nonnull(window);
	g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(
		plugin_required(window, "opengl-spectrum-tdfx"))));
	gtk_check_button_set_active(GTK_CHECK_BUTTON(plugin_required(
		window, "opengl-spectrum-tdfx")), TRUE);
	plugin_config_interleave("libALSA.so");
	plugin_click(window, "opengl-spectrum-ok");
	g_assert_null(plugin_find_window("opengl-spectrum-configure"));
	plugin_config_assert_string("OpenGL Spectrum", "tdfx_fullscreen",
				    "TRUE");
	plugin_config_assert_interleaved("libALSA.so");

	contents = plugin_config_contents();
	g_assert_cmpint(g_chmod(plugin_save_dir, 0500), ==, 0);
	plugin->configure();
	window = plugin_find_window("opengl-spectrum-configure");
	g_assert_nonnull(window);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(plugin_required(
		window, "opengl-spectrum-tdfx")), FALSE);
	plugin_click(window, "opengl-spectrum-ok");
	g_assert_cmpint(g_chmod(plugin_save_dir, 0700), ==, 0);
	plugin_config_assert_contents(contents);
	g_free(contents);

	plugin_close(module);
	module = plugin_open(optional_path, "get_vplugin_info", &info);
	plugin = ((VisPlugin *(*)(void)) info)();
	plugin->configure();
	window = plugin_find_window("opengl-spectrum-configure");
	g_assert_nonnull(window);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(
		plugin_required(window, "opengl-spectrum-tdfx"))));
	gtk_window_destroy(GTK_WINDOW(window));
	plugin_test_pump();
	plugin_config_assert_interleaved("libALSA.so");
	plugin_close(module);
}

int main(int argc, char **argv)
{
	gint status;

	setlocale(LC_ALL, "C");
	plugin_save_env_init();
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	if (argc != 3)
		g_error("usage: %s alsa|opengl /path/to/plugin.so", argv[0]);
	optional_path = argv[2];
	if (strcmp(argv[1], "alsa") == 0)
		g_test_add_func("/plugin-config/output-alsa", test_alsa_save);
	else if (strcmp(argv[1], "opengl") == 0)
		g_test_add_func("/plugin-config/visualization-opengl-spectrum",
				test_opengl_spectrum_save);
	else
		g_error("unknown plugin config mode: %s", argv[1]);
	status = g_test_run();
	plugin_save_env_cleanup();
	return status;
}
