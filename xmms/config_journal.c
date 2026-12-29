#include "config_journal.h"

#include <string.h>

#include "config_persist.h"
#include "eq_store_format.h"

gchar *config_journal_build(ConfigMergePlan *plan, ConfigFile *merged,
			    gsize *length)
{
	ConfigFile *journal = xmms_cfg_new();
	gchar *buffer;
	guint i;

	for (i = 0; plan && i < plan->changes->len; i++)
	{
		ConfigMergeChange *change = g_ptr_array_index(plan->changes, i);
		gchar *value = NULL;

		if (!change->dirty ||
		    g_strcmp0(change->section, "xmms") != 0)
			continue;
		if (xmms_cfg_read_string(merged, change->section, change->key,
					 &value))
		{
			xmms_cfg_write_string(journal, change->section,
					      change->key, value);
			g_free(value);
		}
	}
	buffer = eq_store_config_serialize(journal, length);
	xmms_cfg_free(journal);
	if (length && *length == 0)
	{
		g_free(buffer);
		return NULL;
	}
	return buffer;
}

void config_journal_write(const gchar *filename, const gchar *payload,
			  gsize length)
{
	gchar *path;
	gchar *error = NULL;
	gboolean ok;

	if (!payload || length == 0)
		return;
	path = g_strconcat(filename, ".sync", NULL);
	ok = config_persist_write_atomic(config_persist_default_file_ops(),
					 NULL, path, payload, length, &error);
	if (!ok)
		g_warning("Unable to write settings sync journal %s: %s", path,
			  error ? error : "unknown error");
	g_free(error);
	g_free(path);
}
