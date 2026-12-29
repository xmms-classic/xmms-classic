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

void config_save_note_local(const gchar *section, const gchar *key)
{
	(void) section;
	(void) key;
}
