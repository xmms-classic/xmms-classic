#include "xmms/main_internal.h"

#include <glib.h>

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
	return FALSE;
}

gboolean config_save_key_modified(const gchar *section, const gchar *key,
				  const gchar *current)
{
	(void) section;
	(void) key;
	(void) current;
	return FALSE;
}

void config_save_note_external(const gchar *section, const gchar *key,
			       const gchar *value)
{
	(void) section;
	(void) key;
	(void) value;
}

static guint note_local_calls;
static gchar note_local_last_key[64];

void config_save_note_local(const gchar *section, const gchar *key)
{
	(void) section;
	note_local_calls++;
	g_strlcpy(note_local_last_key, key ? key : "",
		  sizeof (note_local_last_key));
}

void test_prefs_config_reset_note_local(void)
{
	note_local_calls = 0;
	note_local_last_key[0] = '\0';
}

guint test_prefs_config_note_local_calls(void)
{
	return note_local_calls;
}

const gchar *test_prefs_config_last_note_local_key(void)
{
	return note_local_last_key;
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
