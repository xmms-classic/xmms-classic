#include <locale.h>
#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include "input-harness.h"

static gchar *config_dir;
static gchar *config_file;

static GtkWidget *find_named(GtkWidget *root, const char *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_type(GtkWidget *root, GType type)
{
	GtkWidget *child;

	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_type(child, type);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_window(const char *name)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *window = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)), name) == 0)
		{
			window = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return window;
}

static GtkWidget *required(GtkWidget *window, const char *name)
{
	GtkWidget *widget = find_named(window, name);

	g_assert_nonnull(widget);
	return widget;
}

static gboolean check_active(GtkWidget *window, const char *name)
{
	return gtk_check_button_get_active(
		GTK_CHECK_BUTTON(required(window, name)));
}

static const char *entry_text(GtkWidget *window, const char *name)
{
	return gtk_editable_get_text(GTK_EDITABLE(required(window, name)));
}

static int spin_value(GtkWidget *window, const char *name)
{
	return gtk_spin_button_get_value_as_int(
		GTK_SPIN_BUTTON(required(window, name)));
}

static void set_check(GtkWidget *window, const char *name, gboolean active)
{
	gtk_check_button_set_active(GTK_CHECK_BUTTON(required(window, name)),
				    active);
}

static void set_entry(GtkWidget *window, const char *name, const char *text)
{
	gtk_editable_set_text(GTK_EDITABLE(required(window, name)), text);
}

static void click(GtkWidget *window, const char *name)
{
	GtkWidget *button = required(window, name);

	g_assert_true(GTK_IS_BUTTON(button));
	g_signal_emit_by_name(button, "clicked");
}

static void write_config(ConfigFile *cfg)
{
	g_assert_true(xmms_cfg_write_file(cfg, config_file));
	xmms_cfg_free(cfg);
}

static ConfigFile *open_config(void)
{
	ConfigFile *cfg = xmms_cfg_open_file(config_file);

	g_assert_nonnull(cfg);
	return cfg;
}

static void read_string(ConfigFile *cfg, const char *section, const char *key,
			const char *expected)
{
	gchar *value = NULL;

	g_assert_true(xmms_cfg_read_string(cfg, (gchar *) section,
					   (gchar *) key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static void test_defaults(void)
{
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *window;

	g_unlink(config_file);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	g_assert_nonnull(plugin->configure);
	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	g_assert_false(check_active(window, "ffaudio-use-replaygain"));
	g_assert_true(check_active(window, "ffaudio-replaygain-track"));
	g_assert_false(check_active(window, "ffaudio-replaygain-album"));
	g_assert_false(check_active(window, "ffaudio-use-anticlip"));
	g_assert_false(check_active(window, "ffaudio-use-booster"));
	g_assert_cmpint(spin_value(window, "ffaudio-http-buffer-size"), ==, 128);
	g_assert_cmpint(spin_value(window, "ffaudio-http-prebuffer"), ==, 25);
	g_assert_true(check_active(window, "ffaudio-cast-title-streaming"));
	g_assert_false(check_active(window, "ffaudio-use-proxy"));
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-host"), ==,
			"localhost");
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-port"), ==, "8080");
	g_assert_false(check_active(window, "ffaudio-proxy-use-auth"));
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-user"), ==, "");
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-pass"), ==, "");
	g_assert_false(check_active(window, "ffaudio-save-http-stream"));
	const gchar *home = g_get_home_dir();

	g_assert_cmpstr(entry_text(window, "ffaudio-save-http-path"), ==,
			home);
	g_assert_false(check_active(window, "ffaudio-tag-override"));
	g_assert_false(check_active(window, "ffaudio-disable-id3v2"));
	g_assert_cmpstr(entry_text(window, "ffaudio-tag-format"), ==,
			"%p - %t");
	g_assert_false(gtk_widget_is_sensitive(
		required(window, "ffaudio-proxy-fields")));
	g_assert_false(gtk_widget_is_sensitive(
		required(window, "ffaudio-proxy-use-auth")));
	g_assert_false(gtk_widget_is_sensitive(
		required(window, "ffaudio-proxy-auth-fields")));
	g_assert_false(gtk_widget_is_sensitive(
		required(window, "ffaudio-save-http-fields")));
	g_assert_false(gtk_widget_is_sensitive(
		required(window, "ffaudio-tag-format-box")));
	g_assert_false(gtk_widget_is_sensitive(
		required(window, "ffaudio-replaygain-mode")));
	g_assert_null(find_type(window, GTK_TYPE_SCALE));
	click(window, "ffaudio-cancel");
	g_assert_null(find_window("ffaudio-configure"));
	gboolean exists = g_file_test(config_file, G_FILE_TEST_EXISTS);

	g_assert_false(exists);
	input_harness_close();
}

static void test_edit_save_and_preserve_legacy(void)
{
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *window;
	ConfigFile *cfg = xmms_cfg_new();

	g_unlink(config_file);
	xmms_cfg_write_boolean(cfg, "vorbis", "use_replaygain", TRUE);
	xmms_cfg_write_int(cfg, "vorbis", "replaygain_mode", 1);
	xmms_cfg_write_int(cfg, "vorbis", "http_buffer_size", 256);
	xmms_cfg_write_int(cfg, "vorbis", "http_prebuffer", 40);
	xmms_cfg_write_boolean(cfg, "vorbis", "use_proxy", TRUE);
	xmms_cfg_write_string(cfg, "vorbis", "proxy_host", "old-proxy");
	xmms_cfg_write_int(cfg, "vorbis", "proxy_port", 3128);
	xmms_cfg_write_boolean(cfg, "vorbis", "tag_override", TRUE);
	xmms_cfg_write_string(cfg, "vorbis", "tag_format", "%a / %t");
	xmms_cfg_write_boolean(cfg, "MPG123", "title_override", FALSE);
	xmms_cfg_write_string(cfg, "MPG123", "id3_format", "%f");
	xmms_cfg_write_boolean(cfg, "MPG123", "disable_id3v2", TRUE);
	xmms_cfg_write_boolean(cfg, "MPG123", "cast_title_streaming", FALSE);
	write_config(cfg);

	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	g_assert_true(check_active(window, "ffaudio-use-replaygain"));
	g_assert_true(check_active(window, "ffaudio-replaygain-album"));
	g_assert_cmpint(spin_value(window, "ffaudio-http-buffer-size"), ==, 256);
	g_assert_cmpint(spin_value(window, "ffaudio-http-prebuffer"), ==, 40);
	g_assert_false(check_active(window, "ffaudio-cast-title-streaming"));
	g_assert_true(check_active(window, "ffaudio-use-proxy"));
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-host"), ==,
			"old-proxy");
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-port"), ==, "3128");
	g_assert_true(check_active(window, "ffaudio-tag-override"));
	g_assert_true(check_active(window, "ffaudio-disable-id3v2"));
	g_assert_cmpstr(entry_text(window, "ffaudio-tag-format"), ==,
			"%a / %t");

	set_check(window, "ffaudio-use-replaygain", TRUE);
	set_check(window, "ffaudio-replaygain-album", TRUE);
	set_check(window, "ffaudio-use-anticlip", TRUE);
	set_check(window, "ffaudio-use-booster", TRUE);
	gtk_spin_button_set_value(
		GTK_SPIN_BUTTON(required(window, "ffaudio-http-buffer-size")),
		512);
	gtk_spin_button_set_value(
		GTK_SPIN_BUTTON(required(window, "ffaudio-http-prebuffer")), 50);
	set_check(window, "ffaudio-use-proxy", TRUE);
	set_entry(window, "ffaudio-proxy-host", "new-proxy");
	set_entry(window, "ffaudio-proxy-port", "9999");
	set_check(window, "ffaudio-proxy-use-auth", TRUE);
	set_entry(window, "ffaudio-proxy-user", "bob");
	set_entry(window, "ffaudio-proxy-pass", "pw");
	set_check(window, "ffaudio-save-http-stream", TRUE);
	set_entry(window, "ffaudio-save-http-path", "/tmp/streams");
	set_check(window, "ffaudio-cast-title-streaming", TRUE);
	set_check(window, "ffaudio-tag-override", TRUE);
	set_entry(window, "ffaudio-tag-format", "%f (%t)");
	set_check(window, "ffaudio-disable-id3v2", TRUE);
	click(window, "ffaudio-ok");
	g_assert_null(find_window("ffaudio-configure"));

	ConfigFile *saved = open_config();

	read_string(saved, "ffaudio", "use_replaygain", "TRUE");
	read_string(saved, "ffaudio", "replaygain_mode", "1");
	read_string(saved, "ffaudio", "use_anticlip", "TRUE");
	read_string(saved, "ffaudio", "use_booster", "TRUE");
	read_string(saved, "ffaudio", "http_buffer_size", "512");
	read_string(saved, "ffaudio", "http_prebuffer", "50");
	read_string(saved, "ffaudio", "cast_title_streaming", "TRUE");
	read_string(saved, "ffaudio", "use_proxy", "TRUE");
	read_string(saved, "ffaudio", "proxy_host", "new-proxy");
	read_string(saved, "ffaudio", "proxy_port", "9999");
	read_string(saved, "ffaudio", "proxy_use_auth", "TRUE");
	read_string(saved, "ffaudio", "proxy_user", "bob");
	read_string(saved, "ffaudio", "proxy_pass", "pw");
	read_string(saved, "ffaudio", "save_http_stream", "TRUE");
	read_string(saved, "ffaudio", "save_http_path", "/tmp/streams");
	read_string(saved, "ffaudio", "tag_override", "TRUE");
	read_string(saved, "ffaudio", "tag_format", "%f (%t)");
	read_string(saved, "ffaudio", "disable_id3v2", "TRUE");
	read_string(saved, "vorbis", "use_replaygain", "TRUE");
	read_string(saved, "vorbis", "http_buffer_size", "256");
	read_string(saved, "vorbis", "proxy_host", "old-proxy");
	read_string(saved, "vorbis", "tag_format", "%a / %t");
	read_string(saved, "MPG123", "title_override", "FALSE");
	read_string(saved, "MPG123", "id3_format", "%f");
	read_string(saved, "MPG123", "cast_title_streaming", "FALSE");
	xmms_cfg_free(saved);

	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	g_assert_true(check_active(window, "ffaudio-use-replaygain"));
	g_assert_true(check_active(window, "ffaudio-use-anticlip"));
	g_assert_true(check_active(window, "ffaudio-use-booster"));
	g_assert_true(gtk_widget_is_sensitive(
		required(window, "ffaudio-proxy-auth-fields")));
	g_assert_true(gtk_widget_is_sensitive(
		required(window, "ffaudio-save-http-fields")));
	click(window, "ffaudio-cancel");
	g_assert_null(find_window("ffaudio-configure"));
	input_harness_close();
}

static void test_save_preserves_concurrent_edits_and_unknown(void)
{
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *window;
	ConfigFile *cfg = xmms_cfg_new();

	g_unlink(config_file);
	xmms_cfg_write_boolean(cfg, "ffaudio", "use_replaygain", FALSE);
	xmms_cfg_write_string(cfg, "ffaudio", "proxy_user", "old-user");
	xmms_cfg_write_string(cfg, "ffaudio", "proxy_pass", "old-pass");
	xmms_cfg_write_string(cfg, "ffaudio", "proxy_host", "old-host");
	xmms_cfg_write_string(cfg, "ffaudio", "unknown_key", "keep");
	xmms_cfg_write_boolean(cfg, "vorbis", "use_replaygain", TRUE);
	xmms_cfg_write_int(cfg, "vorbis", "http_buffer_size", 256);
	xmms_cfg_write_boolean(cfg, "xmms", "dim_titlebar", FALSE);
	xmms_cfg_write_string(cfg, "future", "keep", "one");
	write_config(cfg);

	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	g_assert_cmpint(spin_value(window, "ffaudio-http-buffer-size"), ==, 256);
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-user"), ==,
			"old-user");
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-pass"), ==,
			"old-pass");

	set_check(window, "ffaudio-use-replaygain", TRUE);
	set_check(window, "ffaudio-use-proxy", TRUE);
	set_entry(window, "ffaudio-proxy-host", "new-host");
	set_entry(window, "ffaudio-proxy-user", "");
	set_entry(window, "ffaudio-proxy-pass", "");

	ConfigFile *disk = open_config();

	xmms_cfg_write_boolean(disk, "xmms", "dim_titlebar", TRUE);
	xmms_cfg_write_int(disk, "xmms", "snap_distance", 37);
	xmms_cfg_write_string(disk, "future", "keep", "two");
	xmms_cfg_write_string(disk, "future", "added", "yes");
	g_assert_true(xmms_cfg_write_file(disk, config_file));
	xmms_cfg_free(disk);

	click(window, "ffaudio-ok");
	g_assert_null(find_window("ffaudio-configure"));

	ConfigFile *saved = open_config();
	gchar *value = NULL;

	read_string(saved, "ffaudio", "use_replaygain", "TRUE");
	read_string(saved, "ffaudio", "http_buffer_size", "256");
	read_string(saved, "ffaudio", "proxy_host", "new-host");
	g_assert_false(xmms_cfg_read_string(saved, "ffaudio", "proxy_user",
					    &value));
	g_assert_null(value);
	g_assert_false(xmms_cfg_read_string(saved, "ffaudio", "proxy_pass",
					    &value));
	g_assert_null(value);
	read_string(saved, "ffaudio", "unknown_key", "keep");
	read_string(saved, "xmms", "dim_titlebar", "TRUE");
	read_string(saved, "xmms", "snap_distance", "37");
	read_string(saved, "future", "keep", "two");
	read_string(saved, "future", "added", "yes");
	read_string(saved, "vorbis", "use_replaygain", "TRUE");
	read_string(saved, "vorbis", "http_buffer_size", "256");
	xmms_cfg_free(saved);

	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	g_assert_true(check_active(window, "ffaudio-use-replaygain"));
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-host"), ==,
			"new-host");
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-user"), ==, "");
	g_assert_cmpstr(entry_text(window, "ffaudio-proxy-pass"), ==, "");
	click(window, "ffaudio-cancel");
	g_assert_null(find_window("ffaudio-configure"));
	input_harness_close();
}

static void test_cancel_does_not_save(void)
{
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *window;
	g_autofree gchar *before = NULL;
	g_autofree gchar *after = NULL;

	g_unlink(config_file);
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_boolean(cfg, "ffaudio", "use_replaygain", FALSE);
	xmms_cfg_write_int(cfg, "ffaudio", "http_buffer_size", 128);
	write_config(cfg);
	gboolean read_ok = g_file_get_contents(config_file, &before, NULL, NULL);

	g_assert_true(read_ok);

	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	gtk_spin_button_set_value(
		GTK_SPIN_BUTTON(required(window, "ffaudio-http-buffer-size")),
		777);
	click(window, "ffaudio-cancel");
	g_assert_null(find_window("ffaudio-configure"));
	read_ok = g_file_get_contents(config_file, &after, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_cmpstr(after, ==, before);
	input_harness_close();
}

static void test_proxy_port_validation(void)
{
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *window;
	ConfigFile *cfg = xmms_cfg_new();

	g_unlink(config_file);
	xmms_cfg_write_boolean(cfg, "ffaudio", "use_proxy", TRUE);
	xmms_cfg_write_string(cfg, "ffaudio", "proxy_host", "proxy");
	write_config(cfg);

	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	set_entry(window, "ffaudio-proxy-port", "not-a-port");
	click(window, "ffaudio-ok");
	g_assert_null(find_window("ffaudio-configure"));
	ConfigFile *saved = open_config();

	read_string(saved, "ffaudio", "proxy_port", "0");
	xmms_cfg_free(saved);

	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	set_entry(window, "ffaudio-proxy-port", "99999");
	click(window, "ffaudio-ok");
	g_assert_null(find_window("ffaudio-configure"));
	saved = open_config();
	read_string(saved, "ffaudio", "proxy_port", "65535");
	xmms_cfg_free(saved);

	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	set_entry(window, "ffaudio-proxy-port", "-5");
	click(window, "ffaudio-ok");
	g_assert_null(find_window("ffaudio-configure"));
	saved = open_config();
	read_string(saved, "ffaudio", "proxy_port", "0");
	xmms_cfg_free(saved);

	plugin->configure();
	window = find_window("ffaudio-configure");
	g_assert_nonnull(window);
	set_entry(window, "ffaudio-proxy-port", "443");
	click(window, "ffaudio-ok");
	g_assert_null(find_window("ffaudio-configure"));
	saved = open_config();
	read_string(saved, "ffaudio", "proxy_port", "443");
	xmms_cfg_free(saved);
	input_harness_close();
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	config_dir = g_dir_make_tmp("xmms-ffaudio-config.XXXXXX", NULL);
	g_assert_nonnull(config_dir);
	config_file = g_build_filename(config_dir, "config", NULL);
	g_setenv("XMMS_USER_DIR", config_dir, TRUE);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio/configure/defaults", test_defaults);
	g_test_add_func("/ffaudio/configure/edit-save-preserve-legacy",
			test_edit_save_and_preserve_legacy);
	g_test_add_func("/ffaudio/configure/save-preserves-concurrent",
			test_save_preserves_concurrent_edits_and_unknown);
	g_test_add_func("/ffaudio/configure/cancel-no-save",
			test_cancel_does_not_save);
	g_test_add_func("/ffaudio/configure/proxy-port-validation",
			test_proxy_port_validation);
	int status = g_test_run();

	g_unlink(config_file);
	g_rmdir(config_dir);
	g_free(config_file);
	g_free(config_dir);
	return status;
}
