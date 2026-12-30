#include <glib.h>
#include <string.h>
#include "xmms.h"
#include "main_internal.h"
#include "equalizer_internal.h"
#include "playlistwin_internal.h"
#include "../xmms/prefs_config.h"
#include "test-prefs-config-stubs.h"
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
static gint scale_calls;
static gint draw_calls;
static gint draw_playlist_calls;
static gint playlist_font_calls;
static gint playlist_update_calls;
static gint info_scan_calls;
static gint info_text_calls;
static gint scroll_calls;
static gint xfont_calls;
static gint mainwin_recreate_calls;
static gint equalizer_recreate_calls;
static gint playlist_recreate_calls;
static PButton dummy_button;
static TextBox dummy_info;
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
	mainwin_recreate_calls++;
}
void equalizerwin_recreate(void)
{
	equalizer_recreate_calls++;
}
void playlistwin_recreate(void)
{
	playlist_recreate_calls++;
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
	scale_calls++;
}

void skinnedwin_draw(SkinnedWindow *window, gboolean force)
{
	(void) window;
	(void) force;
	draw_calls++;
}

void draw_playlist_window(gboolean force)
{
	(void) force;
	draw_playlist_calls++;
}

void playlist_list_set_font(char *font, gint scale)
{
	(void) font;
	(void) scale;
	playlist_font_calls++;
}

void playlistwin_update_list(void)
{
	playlist_update_calls++;
}

void playlist_start_get_info_scan(void)
{
	info_scan_calls++;
}

void mainwin_set_info_text(void)
{
	info_text_calls++;
}

void textbox_set_scroll(TextBox *textbox, gboolean scroll)
{
	(void) textbox;
	(void) scroll;
	scroll_calls++;
}

void textbox_set_xfont(TextBox *textbox, gboolean use_xfont, gchar *fontname)
{
	(void) textbox;
	(void) use_xfont;
	(void) fontname;
	xfont_calls++;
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
	scale_calls = 0;
	draw_calls = 0;
	draw_playlist_calls = 0;
	playlist_font_calls = 0;
	playlist_update_calls = 0;
	info_scan_calls = 0;
	info_text_calls = 0;
	scroll_calls = 0;
	xfont_calls = 0;
	mainwin_recreate_calls = 0;
	equalizer_recreate_calls = 0;
	playlist_recreate_calls = 0;
}

static gchar *current_value(const gchar *key)
{
	gchar *value = NULL;

	g_assert_true(prefs_config_get("xmms", key, &value));
	return value;
}

static void test_batch_invalid_no_partial(void)
{
	PrefsConfigEdit edits[3];
	guint8 statuses[3] = { 0 };
	gchar *snap;
	reset_state();
	snap = current_value("snap_distance");
	edits[0] = (PrefsConfigEdit){ "xmms", "dim_titlebar", "FALSE",
		"TRUE" };
	edits[1] = (PrefsConfigEdit){ "xmms", "snap_distance", snap,
		"not-a-number" };
	g_assert_false(prefs_config_apply(edits, 2, statuses));
	g_assert_false(cfg.dim_titlebar);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 0);

	edits[1] = (PrefsConfigEdit){ "xmms", "snap_distance", snap, "20" };
	edits[2] = (PrefsConfigEdit){ "xmms", "no_such_key", "", "x" };
	g_assert_false(prefs_config_apply(edits, 3, statuses));
	edits[2] = edits[0];
	g_assert_false(prefs_config_apply(edits, 3, statuses));
	edits[2] = (PrefsConfigEdit){ "other", "dim_titlebar", "FALSE",
		"TRUE" };
	g_assert_false(prefs_config_apply(edits, 3, statuses));
	g_assert_false(cfg.dim_titlebar);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 0);
	g_free(snap);
}

static void test_batch_merge_conflict_and_acknowledge(void)
{
	PrefsConfigEdit edits[2];
	guint8 statuses[2] = { 0 };
	gchar *dim;
	gchar *snap;

	reset_state();
	test_prefs_config_reset_note_local();
	dim = current_value("dim_titlebar");
	edits[0] = (PrefsConfigEdit){ "xmms", "dim_titlebar", dim, "TRUE" };
	g_assert_true(prefs_config_apply(edits, 1, statuses));
	g_assert_cmpuint(statuses[0], ==, XMMS_CONFIG_APPLY_OK);
	g_assert_true(cfg.dim_titlebar);
	g_assert_cmpuint(test_prefs_config_note_local_calls(), ==, 1);
	g_assert_cmpstr(test_prefs_config_last_note_local_key(), ==,
			"dim_titlebar");
	g_assert_cmpint(save_calls, ==, 0);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_free(dim);

	g_assert_true(prefs_config_set("xmms", "snap_distance", "25"));
	prefs_config_flush();
	g_assert_cmpuint(test_prefs_config_note_local_calls(), ==, 2);
	save_calls = 0;
	dim = current_value("dim_titlebar");
	snap = current_value("snap_distance");
	edits[0] = (PrefsConfigEdit){ "xmms", "dim_titlebar", dim, "FALSE" };
	edits[1] = (PrefsConfigEdit){ "xmms", "snap_distance", "17", "20" };
	g_assert_true(prefs_config_apply(edits, 2, statuses));
	g_assert_cmpuint(statuses[0], ==, XMMS_CONFIG_APPLY_OK);
	g_assert_cmpuint(statuses[1], ==, XMMS_CONFIG_APPLY_CONFLICT);
	g_assert_cmpuint(test_prefs_config_note_local_calls(), ==, 3);
	g_assert_cmpstr(test_prefs_config_last_note_local_key(), ==,
			"dim_titlebar");
	g_assert_false(cfg.dim_titlebar);
	g_assert_cmpuint(cfg.snap_distance, ==, 25);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);

	save_calls = 0;
	g_free(dim);
	dim = current_value("dim_titlebar");
	edits[0] = (PrefsConfigEdit){ "xmms", "dim_titlebar", "TRUE", "FALSE" };
	g_assert_true(prefs_config_apply(edits, 1, statuses));
	g_assert_cmpuint(statuses[0], ==, XMMS_CONFIG_APPLY_OK);
	g_assert_cmpuint(test_prefs_config_note_local_calls(), ==, 3);
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 0);
	g_free(dim);
	g_free(snap);
}

static void test_batch_selective_effects(void)
{
	static const gchar *playlist_keys[] = {
		"show_numbers_in_pl", "convert_underscore",
		"convert_%20", "use_fontsets", "always_show_cb"
	};
	static const guint playlist_draws[] = { 0, 0, 0, 0, 1 };
	PrefsConfigEdit edits[2];
	guint8 statuses[2] = { 0 };
	gchar *snap;
	guint i;

	reset_state();
	snap = current_value("snap_distance");
	edits[0] = (PrefsConfigEdit){ "xmms", "dim_titlebar", "FALSE",
		"TRUE" };
	edits[1] = (PrefsConfigEdit){ "xmms", "playlist_font", "", "fixed" };
	g_assert_true(prefs_config_apply(edits, 2, statuses));
	g_assert_true(cfg.dim_titlebar);
	g_assert_cmpstr(cfg.playlist_font, ==, "fixed");
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_cmpint(playlist_font_calls, ==, 1);
	g_assert_cmpint(playlist_update_calls, ==, 1);
	g_assert_cmpint(draw_calls, ==, 2);
	g_assert_cmpint(draw_playlist_calls, ==, 1);
	g_assert_cmpint(info_scan_calls, ==, 0);
	g_assert_cmpint(info_text_calls, ==, 0);
	g_assert_cmpint(xfont_calls, ==, 0);
	g_assert_cmpint(scale_calls, ==, 0);
	g_assert_cmpint(mainwin_recreate_calls, ==, 0);

	reset_state();
	edits[0] = (PrefsConfigEdit){ "xmms", "snap_distance", snap, "40" };
	g_assert_true(prefs_config_apply(edits, 1, statuses));
	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_cmpint(draw_calls, ==, 0);
	g_assert_cmpint(draw_playlist_calls, ==, 0);
	g_assert_cmpint(playlist_font_calls, ==, 0);
	g_assert_cmpint(playlist_update_calls, ==, 0);
	g_assert_cmpint(info_scan_calls, ==, 0);
	g_assert_cmpint(xfont_calls, ==, 0);
	g_assert_cmpint(scale_calls, ==, 0);
	g_assert_cmpint(mainwin_recreate_calls, ==, 0);

	for (i = 0; i < G_N_ELEMENTS(playlist_keys); i++)
	{
		reset_state();
		edits[0] = (PrefsConfigEdit){ "xmms", playlist_keys[i],
			"FALSE", "TRUE" };
		g_assert_true(prefs_config_apply(edits, 1, statuses));
		prefs_config_flush();
		g_assert_cmpint(playlist_update_calls, ==,
				playlist_draws[i] ? 0 : 1);
		g_assert_cmpint(draw_playlist_calls, ==,
				playlist_draws[i] ? 0 : 1);
		g_assert_cmpint(draw_calls, ==, playlist_draws[i]);
		g_assert_cmpint(playlist_font_calls, ==, 0);
		g_assert_cmpint(scale_calls, ==, 0);
		g_assert_cmpint(mainwin_recreate_calls, ==, 0);
	}
	g_assert_true(cfg.always_show_cb);
	g_free(snap);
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
	g_test_add_func("/prefsconfig/batch-invalid-no-partial",
			test_batch_invalid_no_partial);
	g_test_add_func("/prefsconfig/batch-merge-conflict-ack",
			test_batch_merge_conflict_and_acknowledge);
	g_test_add_func("/prefsconfig/batch-selective-effects",
			test_batch_selective_effects);
	mainwin_info = &dummy_info;
	main_sw = (SkinnedWindow *) &dummy_info;
	equalizer_sw = (SkinnedWindow *) &dummy_info;
	mainwin_menubtn = &dummy_button;
	mainwin_minimize = &dummy_button;
	mainwin_shade = &dummy_button;
	mainwin_close = &dummy_button;
	equalizerwin_close = &dummy_button;
	playlistwin_shade = &dummy_button;
	playlistwin_close = &dummy_button;
	return g_test_run();
}
