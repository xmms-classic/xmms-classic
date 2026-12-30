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
static gboolean external_pending;
static gchar *local_pending_key;
static gboolean external_modified;
static gchar *external_section;
static gchar *external_key;
static gchar *external_value;
static gint note_local_calls;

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

MenuRow *mainwin_menurow;

void mainwin_menu_set_checked(const gchar *name, gboolean checked)
{
	(void) name;
	(void) checked;
}

void skinnedwin_set_scale_all(gint scale)
{
	(void) scale;
}

void draw_widget(void *w)
{
	(void) w;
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

gboolean config_save_key_loaded(const gchar *section, const gchar *key)
{
	(void) section;
	(void) key;
	return FALSE;
}

gboolean config_save_key_pending(const gchar *section, const gchar *key)
{
	(void) section;
	(void) key;
	return external_pending ||
		(local_pending_key && g_strcmp0(key, local_pending_key) == 0);
}

gboolean config_save_key_modified(const gchar *section, const gchar *key,
				  const gchar *current)
{
	(void) section;
	(void) key;
	(void) current;
	return external_modified;
}

void config_save_note_external(const gchar *section, const gchar *key,
			       const gchar *value)
{
	g_free(external_section);
	g_free(external_key);
	g_free(external_value);
	external_section = g_strdup(section);
	external_key = g_strdup(key);
	external_value = g_strdup(value);
}

static void test_sync_external_protects_local(void)
{
	gchar *value = NULL;

	save_calls = 0;
	playlist_format_calls = 0;
	note_local_calls = 0;
	external_pending = FALSE;
	g_clear_pointer(&local_pending_key, g_free);
	external_modified = FALSE;

	g_assert_true(prefs_config_set("xmms", "dim_titlebar", "TRUE"));
	g_assert_cmpint(note_local_calls, ==, 1);
	g_assert_true(prefs_config_get("xmms", "dim_titlebar", &value));
	g_assert_cmpstr(value, ==, "TRUE");
	g_free(value);
	value = NULL;

	g_assert_true(prefs_config_sync_value("xmms", "snap_distance", "30"));
	g_assert_cmpuint(cfg.snap_distance, ==, 30);
	g_assert_cmpstr(external_key, ==, "snap_distance");
	g_assert_cmpstr(external_value, ==, "30");
	g_assert_cmpint(save_calls, ==, 0);
	g_assert_cmpint(note_local_calls, ==, 1);

	g_assert_true(prefs_config_sync_value("xmms", "dim_titlebar", "FALSE"));
	g_assert_true(cfg.dim_titlebar);
	g_assert_cmpint(note_local_calls, ==, 1);

	prefs_config_flush();
	g_assert_cmpint(save_calls, ==, 1);
	g_assert_cmpstr(local_pending_key, ==, "dim_titlebar");
	g_assert_true(prefs_config_sync_value("xmms", "dim_titlebar", "FALSE"));
	g_assert_true(cfg.dim_titlebar);
	g_assert_cmpint(note_local_calls, ==, 1);
	g_clear_pointer(&local_pending_key, g_free);
	g_assert_true(prefs_config_sync_value("xmms", "dim_titlebar", "FALSE"));
	g_assert_false(cfg.dim_titlebar);
	g_assert_cmpint(note_local_calls, ==, 1);

	external_modified = TRUE;
	g_assert_true(prefs_config_sync_value("xmms", "snap_distance", "40"));
	g_assert_cmpuint(cfg.snap_distance, ==, 30);
	external_modified = FALSE;

	external_pending = TRUE;
	g_assert_true(prefs_config_sync_value("xmms", "snap_distance", "45"));
	g_assert_cmpuint(cfg.snap_distance, ==, 30);
	external_pending = FALSE;
	g_assert_cmpint(note_local_calls, ==, 1);

	g_assert_false(prefs_config_sync_value("xmms", "snap_distance", "bad"));
	g_assert_true(prefs_config_sync_value("xmms", "unknown_key", "1"));

	g_assert_true(prefs_config_sync_value("xmms", "use_pl_metadata",
					      "FALSE"));
	g_assert_cmpint(playlist_format_calls, ==, 1);
	g_assert_cmpint(note_local_calls, ==, 1);
	g_free(cfg.playlist_font);
	g_free(cfg.mainwin_font);
	g_free(cfg.gentitle_format);
	g_free(cfg.eqpreset_default_file);
	g_free(cfg.eqpreset_extension);
	g_clear_pointer(&external_section, g_free);
	g_clear_pointer(&external_key, g_free);
	g_clear_pointer(&external_value, g_free);
	g_clear_pointer(&local_pending_key, g_free);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	cfg.eqpreset_default_file = g_strdup(XMMS_DEFAULT_EQPRESET_DEFAULT_FILE);
	cfg.eqpreset_extension = g_strdup(XMMS_DEFAULT_EQPRESET_EXTENSION);
	cfg.use_pl_metadata = TRUE;
	g_test_add_func("/prefsconfig/sync-external-protects-local",
			test_sync_external_protects_local);
	return g_test_run();
}

void config_save_note_local(const gchar *section, const gchar *key)
{
	(void) section;
	note_local_calls++;
	g_free(local_pending_key);
	local_pending_key = g_strdup(key);
}
