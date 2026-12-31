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
#include "xmms/plugin.h"

static const gchar *disk_writer_path;
static const gchar *echo_path;
static const gchar *stereo_path;
static const gchar *blur_scope_path;

gint get_playlist_position(void)
{
	return 0;
}

gchar *playlist_get_filename(gint pos)
{
	(void) pos;
	return g_strdup("silent.mp3");
}

gchar *playlist_get_songtitle(gint pos)
{
	(void) pos;
	return g_strdup("Silent");
}

EffectPlugin *get_current_effect_plugin(void)
{
	return NULL;
}

int effects_enabled(void)
{
	return 0;
}

gint ctrlsocket_get_session_id(void)
{
	return -1;
}

static const gchar common_config[] =
	"[xmms]\n"
	"outputplugin=libdisk_writer.so\n"
	"enabled_eplugins=libecho.so,libstereo.so\n"
	"enabled_vplugins=libbscope.so\n"
	"[unknown]\n"
	"keep=value\n";

static const gchar disk_writer_config[] =
	"[xmms]\n"
	"outputplugin=libdisk_writer.so\n"
	"enabled_eplugins=libecho.so,libstereo.so\n"
	"[unknown]\n"
	"keep=value\n"
	"[disk_writer]\n"
	"file_path=/old\n"
	"use_suffix=FALSE\n";

static void test_disk_writer_save(void)
{
	GModule *module;
	gpointer info = NULL;
	OutputPlugin *plugin;
	GtkWidget *window;
	gchar *wav_path;
	gchar *contents = NULL;
	gsize length = 0;
	gint16 silence[2048] = { 0 };

	plugin_config_reset(disk_writer_config);
	module = plugin_open(disk_writer_path, "get_oplugin_info", &info);
	plugin = ((OutputPlugin *(*)(void)) info)();
	g_assert_nonnull(plugin->configure);
	plugin->init();
	plugin->configure();
	window = plugin_find_window("disk-writer-configure");
	g_assert_nonnull(window);
	gtk_editable_set_text(GTK_EDITABLE(plugin_required(
		window, "disk-writer-path")), plugin_save_dir);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(plugin_required(
		window, "disk-writer-use-suffix")), TRUE);
	plugin_config_interleave("libALSA.so");
	plugin_click(window, "disk-writer-ok");
	g_assert_null(plugin_find_window("disk-writer-configure"));
	plugin_config_assert_string("disk_writer", "file_path",
				    plugin_save_dir);
	plugin_config_assert_string("disk_writer", "use_suffix", "TRUE");
	plugin_config_assert_interleaved("libALSA.so");

	g_assert_cmpint(plugin->open_audio(FMT_S16_LE, 44100, 2), !=, 0);
	plugin->write_audio(silence, sizeof silence);
	plugin->close_audio();
	gint16 changed[1024];
	for (gsize i = 0; i < G_N_ELEMENTS(changed); i++)
		changed[i] = 0x1234;
	g_assert_cmpint(plugin->open_audio(FMT_S16_LE, 48000, 1), !=, 0);
	plugin->write_audio(changed, sizeof changed);
	plugin->close_audio();
	wav_path = g_build_filename(plugin_save_dir, "silent.mp3.wav", NULL);
	gchar *variant_path = g_build_filename(plugin_save_dir,
					       "silent.mp3-1.wav", NULL);
	gchar *variant = NULL;
	gsize variant_length = 0;
	gboolean read_ok = g_file_get_contents(wav_path, &contents, &length,
					       NULL);

	g_assert_true(read_ok);
	g_assert_cmpuint(length, >=, 44 + sizeof silence);
	g_assert_cmpint(memcmp(contents, "RIFF", 4), ==, 0);
	for (gsize i = 44; i < 44 + sizeof silence; i++)
		g_assert_cmpuint((guchar) contents[i], ==, 0);
	read_ok = g_file_get_contents(variant_path, &variant,
				      &variant_length, NULL);
	g_assert_true(read_ok);
	g_assert_cmpuint(variant_length, >=, 44 + sizeof changed);
	g_assert_cmpint(memcmp(variant, "RIFF", 4), ==, 0);
	for (gsize i = 44; i < 44 + sizeof changed; i++)
		g_assert_cmpuint((guchar) variant[i], ==, i % 2 ? 0x12 : 0x34);
	g_free(contents);
	g_free(variant);
	g_unlink(wav_path);
	g_unlink(variant_path);
	g_free(wav_path);
	g_free(variant_path);

	contents = plugin_config_contents();
	g_assert_cmpint(g_chmod(plugin_save_dir, 0500), ==, 0);
	plugin->configure();
	window = plugin_find_window("disk-writer-configure");
	g_assert_nonnull(window);
	gtk_editable_set_text(GTK_EDITABLE(plugin_required(
		window, "disk-writer-path")), "/failed/path");
	plugin_click(window, "disk-writer-ok");
	g_assert_cmpint(g_chmod(plugin_save_dir, 0700), ==, 0);
	plugin_config_assert_contents(contents);
	g_free(contents);

	plugin_close(module);
	module = plugin_open(disk_writer_path, "get_oplugin_info", &info);
	plugin = ((OutputPlugin *(*)(void)) info)();
	plugin->init();
	plugin->configure();
	window = plugin_find_window("disk-writer-configure");
	g_assert_nonnull(window);
	g_assert_cmpstr(gtk_editable_get_text(GTK_EDITABLE(plugin_required(
		window, "disk-writer-path"))), ==, plugin_save_dir);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(
		plugin_required(window, "disk-writer-use-suffix"))));
	gtk_window_destroy(GTK_WINDOW(window));
	plugin_test_pump();
	plugin_config_assert_interleaved("libALSA.so");
	plugin_close(module);
}

static const gchar echo_config[] =
	"[xmms]\n"
	"outputplugin=libdisk_writer.so\n"
	"enabled_eplugins=libecho.so\n"
	"[unknown]\n"
	"keep=value\n"
	"[echo_plugin]\n"
	"delay=300\n"
	"feedback=40\n"
	"volume=20\n"
	"enable_surround=FALSE\n";

static void test_echo_save(void)
{
	GModule *module;
	gpointer info = NULL;
	EffectPlugin *plugin;
	GtkWidget *window;
	gchar *contents;
	gint16 silence[128] = { 0 };
	gpointer buffer = silence;
	gsize i;

	plugin_config_reset(echo_config);
	module = plugin_open(echo_path, "get_eplugin_info", &info);
	plugin = ((EffectPlugin *(*)(void)) info)();
	plugin->init();
	plugin->configure();
	window = plugin_find_window("echo-configure");
	g_assert_nonnull(window);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "echo-delay"))), ==, 300.0);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "echo-feedback"))), ==, 40.0);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "echo-volume"))), ==, 20.0);
	g_assert_false(gtk_check_button_get_active(GTK_CHECK_BUTTON(
		plugin_required(window, "echo-surround"))));
	gtk_range_set_value(GTK_RANGE(plugin_required(window, "echo-delay")),
			    250.0);
	gtk_range_set_value(GTK_RANGE(plugin_required(window, "echo-feedback")),
			    60.0);
	gtk_range_set_value(GTK_RANGE(plugin_required(window, "echo-volume")),
			    80.0);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(plugin_required(
		window, "echo-surround")), TRUE);
	plugin_config_interleave("libALSA.so");
	plugin_click(window, "echo-apply");
	plugin_config_assert_string("echo_plugin", "delay", "250");
	plugin_config_assert_string("echo_plugin", "feedback", "60");
	plugin_config_assert_string("echo_plugin", "volume", "80");
	plugin_config_assert_string("echo_plugin", "enable_surround", "TRUE");
	plugin_config_assert_interleaved("libALSA.so");
	gtk_range_set_value(GTK_RANGE(plugin_required(window, "echo-volume")),
			    75.0);
	plugin_click(window, "echo-ok");
	g_assert_null(plugin_find_window("echo-configure"));
	plugin_config_assert_string("echo_plugin", "volume", "75");
	plugin_config_assert_interleaved("libALSA.so");

	g_assert_cmpint(plugin->mod_samples(&buffer, sizeof silence,
					    FMT_S16_NE, 44100, 2), ==,
			(gint) sizeof silence);
	for (i = 0; i < G_N_ELEMENTS(silence); i++)
		g_assert_cmpint(silence[i], ==, 0);

	contents = plugin_config_contents();
	g_assert_cmpint(g_chmod(plugin_save_dir, 0500), ==, 0);
	plugin->configure();
	window = plugin_find_window("echo-configure");
	g_assert_nonnull(window);
	gtk_range_set_value(GTK_RANGE(plugin_required(window, "echo-delay")),
			    500.0);
	plugin_click(window, "echo-ok");
	g_assert_cmpint(g_chmod(plugin_save_dir, 0700), ==, 0);
	plugin_config_assert_contents(contents);
	g_free(contents);

	if (plugin->cleanup)
		plugin->cleanup();
	plugin_close(module);
	module = plugin_open(echo_path, "get_eplugin_info", &info);
	plugin = ((EffectPlugin *(*)(void)) info)();
	plugin->init();
	plugin->configure();
	window = plugin_find_window("echo-configure");
	g_assert_nonnull(window);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "echo-delay"))), ==, 250.0);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "echo-feedback"))), ==, 60.0);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "echo-volume"))), ==, 75.0);
	g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(
		plugin_required(window, "echo-surround"))));
	gtk_window_destroy(GTK_WINDOW(window));
	plugin_test_pump();
	plugin_close(module);
}

static const gchar stereo_config[] =
	"[xmms]\n"
	"outputplugin=libdisk_writer.so\n"
	"enabled_eplugins=libecho.so,libstereo.so\n"
	"[unknown]\n"
	"keep=value\n"
	"[extra_stereo]\n"
	"intensity=1.5\n";

static void test_stereo_save(void)
{
	GModule *module;
	gpointer info = NULL;
	EffectPlugin *plugin;
	GtkWidget *window;
	gchar *contents;
	gint16 silence[64] = { 0 };
	gpointer buffer = silence;

	plugin_config_reset(stereo_config);
	module = plugin_open(stereo_path, "get_eplugin_info", &info);
	plugin = ((EffectPlugin *(*)(void)) info)();
	plugin->init();
	plugin->configure();
	window = plugin_find_window("stereo-configure");
	g_assert_nonnull(window);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "stereo-intensity"))), ==, 1.5);
	gtk_range_set_value(GTK_RANGE(plugin_required(window,
						     "stereo-intensity")), 4.5);
	plugin_config_interleave("libALSA.so");
	plugin_click(window, "stereo-apply");
	plugin_config_assert_string("extra_stereo", "intensity", "1.5");
	plugin_config_assert_interleaved("libALSA.so");
	plugin_click(window, "stereo-ok");
	g_assert_null(plugin_find_window("stereo-configure"));
	plugin_config_assert_string("extra_stereo", "intensity", "4.5");
	plugin_config_assert_interleaved("libALSA.so");

	g_assert_cmpint(plugin->mod_samples(&buffer, sizeof silence,
					    FMT_S16_NE, 44100, 2), ==,
			(gint) sizeof silence);

	contents = plugin_config_contents();
	g_assert_cmpint(g_chmod(plugin_save_dir, 0500), ==, 0);
	plugin->configure();
	window = plugin_find_window("stereo-configure");
	g_assert_nonnull(window);
	gtk_range_set_value(GTK_RANGE(plugin_required(window,
						     "stereo-intensity")), 9.5);
	plugin_click(window, "stereo-ok");
	g_assert_cmpint(g_chmod(plugin_save_dir, 0700), ==, 0);
	plugin_config_assert_contents(contents);
	g_free(contents);

	plugin_close(module);
	module = plugin_open(stereo_path, "get_eplugin_info", &info);
	plugin = ((EffectPlugin *(*)(void)) info)();
	plugin->init();
	plugin->configure();
	window = plugin_find_window("stereo-configure");
	g_assert_nonnull(window);
	g_assert_cmpfloat(gtk_range_get_value(GTK_RANGE(plugin_required(
		window, "stereo-intensity"))), ==, 4.5);
	gtk_window_destroy(GTK_WINDOW(window));
	plugin_test_pump();
	plugin_close(module);
}

static const gchar blur_scope_config[] =
	"[xmms]\n"
	"outputplugin=libdisk_writer.so\n"
	"enabled_vplugins=libbscope.so\n"
	"[unknown]\n"
	"keep=value\n"
	"[BlurScope]\n"
	"color=1122867\n";

static void disable_plugin(VisPlugin *plugin)
{
	(void) plugin;
}

static void test_blur_scope_save(void)
{
	GModule *module;
	gpointer info = NULL;
	VisPlugin *plugin;
	GtkWidget *window;
	GtkColorDialogButton *picker;
	GdkRGBA color = { 1.0, 0.5, 0.0, 1.0 };
	gchar expected_color[16];
	guint32 expected = (255u << 16) | ((guint32) (255.0 * 0.5) << 8);
	gchar *contents;
	gint16 pcm[2][512] = { { 0 } };

	g_snprintf(expected_color, sizeof expected_color, "%d", (gint) expected);
	plugin_config_reset(blur_scope_config);
	module = plugin_open(blur_scope_path, "get_vplugin_info", &info);
	plugin = ((VisPlugin *(*)(void)) info)();
	plugin->disable_plugin = disable_plugin;
	plugin->configure();
	window = plugin_find_window("blur-scope-configure");
	g_assert_nonnull(window);
	picker = GTK_COLOR_DIALOG_BUTTON(plugin_required(window,
							 "blur-scope-color"));
	g_assert_cmpfloat(gtk_color_dialog_button_get_rgba(picker)->red,
			  >, 0.0);
	gtk_color_dialog_button_set_rgba(picker, &color);
	plugin_config_interleave("libALSA.so");
	plugin_click(window, "blur-scope-ok");
	g_assert_null(plugin_find_window("blur-scope-configure"));
	plugin_config_assert_string("BlurScope", "color", expected_color);
	plugin_config_assert_interleaved("libALSA.so");

	plugin->init();
	plugin->render_pcm(pcm);
	plugin->cleanup();
	plugin_test_pump();

	contents = plugin_config_contents();
	g_assert_cmpint(g_chmod(plugin_save_dir, 0500), ==, 0);
	plugin->configure();
	window = plugin_find_window("blur-scope-configure");
	g_assert_nonnull(window);
	picker = GTK_COLOR_DIALOG_BUTTON(plugin_required(window,
							 "blur-scope-color"));
	color = (GdkRGBA){ 0.0, 0.0, 1.0, 1.0 };
	gtk_color_dialog_button_set_rgba(picker, &color);
	plugin_click(window, "blur-scope-ok");
	g_assert_cmpint(g_chmod(plugin_save_dir, 0700), ==, 0);
	plugin_config_assert_contents(contents);
	g_free(contents);

	plugin_close(module);
	module = plugin_open(blur_scope_path, "get_vplugin_info", &info);
	plugin = ((VisPlugin *(*)(void)) info)();
	plugin->disable_plugin = disable_plugin;
	plugin->configure();
	window = plugin_find_window("blur-scope-configure");
	g_assert_nonnull(window);
	picker = GTK_COLOR_DIALOG_BUTTON(plugin_required(window,
							 "blur-scope-color"));
	const GdkRGBA *saved = gtk_color_dialog_button_get_rgba(picker);

	g_assert_cmpfloat_with_epsilon(saved->red, 255.0 / 256.0, 0.01);
	g_assert_cmpfloat_with_epsilon(saved->green,
				      (gdouble) (expected >> 8 & 0xff) / 256.0,
				      0.01);
	g_assert_cmpfloat_with_epsilon(saved->blue,
				      (gdouble) (expected & 0xff) / 256.0,
				      0.01);
	gtk_window_destroy(GTK_WINDOW(window));
	plugin_test_pump();
	plugin_close(module);
}

static void test_public_config_entry_points(void)
{
	ConfigFile *cfg;
	ConfigFile *private_cfg;
	XmmsCfgChange change = { "public", "sparse", "two" };
	gchar *private_path;

	plugin_config_reset("[public]\nkey=one\n");
	cfg = xmms_cfg_open_default_file();
	g_assert_nonnull(cfg);
	plugin_config_assert_string("public", "key", "one");
	xmms_cfg_write_string(cfg, "public", "written", "yes");
	g_assert_true(xmms_cfg_write_default_file(cfg));
	xmms_cfg_free(cfg);
	plugin_config_assert_string("public", "written", "yes");
	g_assert_true(xmms_cfg_apply_default_changes(&change, 1));
	plugin_config_assert_string("public", "sparse", "two");
	plugin_config_assert_string("public", "written", "yes");

	private_path = g_build_filename(plugin_save_dir, "private.conf", NULL);
	private_cfg = xmms_cfg_new();
	xmms_cfg_write_string(private_cfg, "private", "value", "kept");
	g_assert_true(xmms_cfg_write_file(private_cfg, private_path));
	xmms_cfg_free(private_cfg);
	private_cfg = xmms_cfg_open_file(private_path);
	g_assert_nonnull(private_cfg);
	gchar *value = NULL;

	g_assert_true(xmms_cfg_read_string(private_cfg, "private", "value",
					   &value));
	g_assert_cmpstr(value, ==, "kept");
	g_free(value);
	xmms_cfg_free(private_cfg);
	g_unlink(private_path);
	g_free(private_path);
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
	if (argc != 5)
		g_error("usage: %s disk-writer echo stereo blur-scope", argv[0]);
	disk_writer_path = argv[1];
	echo_path = argv[2];
	stereo_path = argv[3];
	blur_scope_path = argv[4];
	g_test_add_func("/plugin-config/output-disk-writer",
			test_disk_writer_save);
	g_test_add_func("/plugin-config/effect-echo", test_echo_save);
	g_test_add_func("/plugin-config/effect-stereo", test_stereo_save);
	g_test_add_func("/plugin-config/visualization-blur-scope",
			test_blur_scope_save);
	g_test_add_func("/plugin-config/public-entry-points",
			test_public_config_entry_points);
	status = g_test_run();
	plugin_save_env_cleanup();
	return status;
}
