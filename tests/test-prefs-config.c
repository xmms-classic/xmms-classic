#include <glib.h>
#include <string.h>

#include "xmms.h"
#include "main_internal.h"
#include "equalizer_internal.h"
#include "playlistwin_internal.h"
#include "../xmms/prefs_config.h"

Config cfg;
TextBox *mainwin_info;
SkinnedWindow *main_sw, *equalizer_sw;
GtkWidget *equalizerwin, *playlistwin;
PButton *mainwin_menubtn, *mainwin_minimize, *mainwin_shade, *mainwin_close;
PButton *equalizerwin_close;
PButton *playlistwin_shade, *playlistwin_close;
gboolean mainwin_focus, equalizerwin_focus, playlistwin_focus;

static gint save_calls;
static gint playlist_format_calls;

void save_config(void)
{
	save_calls++;
}

void playlist_persist_format_changed(void)
{
	playlist_format_calls++;
}

void mainwin_recreate(void)
{
}

void equalizerwin_recreate(void)
{
}

void playlistwin_recreate(void)
{
}

void hint_set_always(gboolean always)
{
	(void) always;
}

void hint_set_sticky(gboolean sticky)
{
	(void) sticky;
}

void hint_set_skip_winlist(GtkWidget *window)
{
	(void) window;
}

void skinnedwin_set_scale(SkinnedWindow *window, gint scale)
{
	(void) window;
	(void) scale;
}

void skinnedwin_draw(SkinnedWindow *window, gboolean force)
{
	(void) window;
	(void) force;
}

void draw_playlist_window(gboolean force)
{
	(void) force;
}

void playlist_list_set_font(char *font, gint scale)
{
	(void) font;
	(void) scale;
}

void playlistwin_update_list(void)
{
}

void playlist_start_get_info_scan(void)
{
}

void mainwin_set_info_text(void)
{
}

void textbox_set_scroll(TextBox *textbox, gboolean scroll)
{
	(void) textbox;
	(void) scroll;
}

void textbox_set_xfont(TextBox *textbox, gboolean use_xfont, gchar *fontname)
{
	(void) textbox;
	(void) use_xfont;
	(void) fontname;
}

static void reset_state(void)
{
	g_free(cfg.playlist_font);
	g_free(cfg.mainwin_font);
	g_free(cfg.gentitle_format);
	g_free(cfg.eqpreset_default_file);
	g_free(cfg.eqpreset_extension);
	memset(&cfg, 0, sizeof (cfg));
	save_calls = 0;
	playlist_format_calls = 0;
}

static void test_known_keys(void)
{
	reset_state();
	g_assert_true(prefs_config_known("xmms", "dim_titlebar"));
	g_assert_true(prefs_config_known("xmms", "playlist_font"));
	g_assert_true(prefs_config_known("xmms", "eqpreset_default_file"));
	g_assert_true(prefs_config_known("xmms", "eqpreset_extension"));
	g_assert_false(prefs_config_known("xmms", "no_such_key"));
	g_assert_false(prefs_config_known("other", "dim_titlebar"));
}

static void test_boolean_round_trip(void)
{
	gchar *value = NULL;

	reset_state();

	g_assert_true(prefs_config_get("xmms", "dim_titlebar", &value));
	g_assert_cmpstr(value, ==, "FALSE");
	g_free(value);
	value = NULL;

	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "TRUE"));
	g_assert_true(cfg.dim_titlebar);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_true(prefs_config_get("xmms", "dim_titlebar", &value));
	g_assert_cmpstr(value, ==, "TRUE");
	g_free(value);

	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "TRUE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_false(prefs_config_set("xmms", "dim_titlebar", "maybe"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
}

static void test_integer_and_string_values(void)
{
	gchar *value = NULL;

	reset_state();

	g_assert_true(prefs_config_set("xmms", "snap_distance", "17"));
	g_assert_cmpuint(cfg.snap_distance, ==, 17);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_true(prefs_config_get("xmms", "snap_distance", &value));
	g_assert_cmpstr(value, ==, "17");
	g_free(value);
	value = NULL;

	g_assert_true(prefs_config_set("xmms", "playlist_font", "fixed"));
	g_assert_cmpstr(cfg.playlist_font, ==, "fixed");
	g_assert_true(prefs_config_get("xmms", "playlist_font", &value));
	g_assert_cmpstr(value, ==, "fixed");
	g_free(value);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);

	g_assert_false(prefs_config_set("xmms", "snap_distance", "not-a-number"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);
	g_assert_false(prefs_config_set("xmms", "no_such_key", "value"));
	g_assert_false(prefs_config_set("other", "dim_titlebar", "TRUE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);
}

static void test_normalized_unchanged(void)
{
	reset_state();

	g_assert_true(prefs_config_set("xmms", "snap_distance", "17"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_true(prefs_config_set("xmms", "snap_distance", "017"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);

	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "yes"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);
	g_assert_true(cfg.dim_titlebar);
	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "TRUE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);
	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "1"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);

	g_assert_true(prefs_config_set("xmms", "mouse_wheel_change", "0"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 3);
	g_assert_cmpint(cfg.mouse_change, ==, 1);
	g_assert_true(prefs_config_set("xmms", "mouse_wheel_change", "1"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 3);
}

static void test_playlist_format_separate(void)
{
	reset_state();

	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "TRUE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_cmpint(playlist_format_calls, ==, 0);

	g_assert_true(prefs_config_set("xmms", "playlist_font", "fixed"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 2);
	g_assert_cmpint(playlist_format_calls, ==, 0);

	g_assert_true(prefs_config_set("xmms", "use_pl_metadata", "TRUE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 3);
	g_assert_cmpint(playlist_format_calls, ==, 1);
	g_assert_true(cfg.use_pl_metadata);

	g_assert_true(prefs_config_set("xmms", "use_pl_metadata", "TRUE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 3);
	g_assert_cmpint(playlist_format_calls, ==, 1);

	g_assert_true(prefs_config_set("xmms", "use_pl_metadata", "FALSE"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 4);
	g_assert_cmpint(playlist_format_calls, ==, 2);
	g_assert_false(cfg.use_pl_metadata);

	g_assert_false(prefs_config_set("xmms", "use_pl_metadata", "maybe"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 4);
	g_assert_cmpint(playlist_format_calls, ==, 2);
}

static void assert_config_string(const gchar *key, const gchar *expected)
{
	gchar *value = NULL;

	g_assert_true(prefs_config_get("xmms", key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static void test_preset_settings_live(void)
{
	reset_state();
	assert_config_string("eqpreset_default_file", "dir_default.preset");
	assert_config_string("eqpreset_extension", "preset");
	g_assert_true(prefs_config_set("xmms", "eqpreset_default_file",
				       "dir_default.preset"));
	g_assert_true(prefs_config_set("xmms", "eqpreset_extension",
				       "preset"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 0);

	g_assert_true(prefs_config_set("xmms", "eqpreset_default_file",
				       "custom.preset"));
	g_assert_true(prefs_config_set("xmms", "eqpreset_extension", "eqp"));
	g_assert_cmpstr(cfg.eqpreset_default_file, ==, "custom.preset");
	g_assert_cmpstr(cfg.eqpreset_extension, ==, "eqp");
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	assert_config_string("eqpreset_default_file", "custom.preset");
	assert_config_string("eqpreset_extension", "eqp");

	g_assert_true(prefs_config_set("xmms", "eqpreset_default_file",
				       "custom.preset"));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	reset_state();
	g_test_add_func("/prefsconfig/known-keys", test_known_keys);
	g_test_add_func("/prefsconfig/boolean-round-trip",
			test_boolean_round_trip);
	g_test_add_func("/prefsconfig/integer-and-string",
			test_integer_and_string_values);
	g_test_add_func("/prefsconfig/normalized-unchanged",
			test_normalized_unchanged);
	g_test_add_func("/prefsconfig/playlist-format-separate",
			test_playlist_format_separate);
	g_test_add_func("/prefsconfig/preset-settings-live",
			test_preset_settings_live);
	return g_test_run();
}
