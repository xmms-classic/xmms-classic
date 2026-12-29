/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <errno.h>
#include <math.h>

#include "config_persist.h"
#include "eq_gain.h"
#include "eq_store_format.h"

EqGainFormat eq_store_format_read(ConfigFile * cfg, const gchar * section,
				  const gchar * key, gchar ** unknown_value)
{
	gchar *value = NULL;

	if (unknown_value)
		*unknown_value = NULL;
	if (!xmms_cfg_read_string(cfg, (gchar *) section, (gchar *) key,
				  &value))
		return EQ_GAIN_FORMAT_ABSENT;
	if (g_strcmp0(value, EQ_GAIN_FORMAT_DB_V1_VALUE) == 0)
	{
		g_free(value);
		return EQ_GAIN_FORMAT_DB_V1;
	}
	if (unknown_value)
		*unknown_value = value;
	else
		g_free(value);
	return EQ_GAIN_FORMAT_UNKNOWN;
}

EqGainValueResult eq_store_read_number(ConfigFile * cfg,
				       const gchar * section,
				       const gchar * key, gdouble * out)
{
	gchar *text = NULL;
	gchar *end = NULL;
	gdouble value;

	if (!xmms_cfg_read_string(cfg, (gchar *) section, (gchar *) key,
				  &text))
		return EQ_GAIN_VALUE_MISSING;
	errno = 0;
	value = g_ascii_strtod(text, &end);
	while (end && g_ascii_isspace(*end))
		end++;
	if (end == text || (end && *end) || !isfinite(value))
	{
		g_free(text);
		return EQ_GAIN_VALUE_INVALID;
	}
	g_free(text);
	if (out)
		*out = value;
	return EQ_GAIN_VALUE_VALID;
}

EqGainValueResult eq_store_read_gain(ConfigFile * cfg, const gchar * section,
				     const gchar * key, gboolean legacy,
				     gfloat * out)
{
	EqGainValueResult result;
	gdouble value = 0.0;
	gboolean ok;

	result = eq_store_read_number(cfg, section, key, &value);
	if (result != EQ_GAIN_VALUE_VALID)
		return result;
	if (legacy)
		ok = eq_gain_legacy_to_db(value, out);
	else
		ok = eq_gain_clamp_db(value, out);
	return ok ? EQ_GAIN_VALUE_VALID : EQ_GAIN_VALUE_INVALID;
}

void eq_store_write_gain(ConfigFile * cfg, const gchar * section,
			 const gchar * key, gfloat db)
{
	gchar value[G_ASCII_DTOSTR_BUF_SIZE] = { 0 };

	g_ascii_formatd(value, sizeof (value), "%.9g", (gdouble) db);
	xmms_cfg_write_string(cfg, (gchar *) section, (gchar *) key, value);
}

gchar *eq_store_backup_path(const gchar * filename)
{
	return g_strconcat(filename, EQ_STORE_BACKUP_SUFFIX, NULL);
}

gboolean eq_store_write_file_atomic(const gchar * filename,
				    const gchar * contents, gsize length,
				    gchar ** error)
{
	return config_persist_write_atomic(
		config_persist_default_file_ops(), NULL, filename,
		contents, length, error);
}

gchar *eq_store_config_serialize(ConfigFile * cfg, gsize * length)
{
	GString *out = g_string_new(NULL);
	GList *section_node, *line_node;

	for (section_node = cfg->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;

		if (!section->lines)
			continue;
		g_string_append_printf(out, "[%s]\n", section->name);
		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;

			g_string_append_printf(out, "%s=%s\n", line->key,
					       line->value);
		}
		g_string_append_c(out, '\n');
	}
	if (length)
		*length = out->len;
	return g_string_free(out, FALSE);
}

gboolean eq_store_write_config_atomic(ConfigFile * cfg,
				      const gchar * filename,
				      gchar ** error)
{
	gchar *contents;
	gsize length = 0;
	gboolean ok;

	contents = eq_store_config_serialize(cfg, &length);
	ok = eq_store_write_file_atomic(filename, contents, length, error);
	g_free(contents);
	return ok;
}

#ifdef XMMS_EQ_STORE_TEST_HOOK
static EqStoreBackupHook eq_store_backup_hook;

void eq_store_test_set_backup_hook(EqStoreBackupHook hook)
{
	eq_store_backup_hook = hook;
}
#endif

gboolean eq_store_ensure_backup(const gchar * filename, gchar ** error)
{
	gchar *backup;
	gchar *contents = NULL;
	gsize length = 0;
	gboolean ok;

	if (error)
		*error = NULL;
	backup = eq_store_backup_path(filename);
	if (g_file_test(backup, G_FILE_TEST_IS_REGULAR))
	{
		g_free(backup);
		return TRUE;
	}
	if (g_file_test(backup, G_FILE_TEST_EXISTS))
	{
		if (error)
			*error = g_strdup("backup: existing backup is not regular");
		g_free(backup);
		return FALSE;
	}
	if (!g_file_test(filename, G_FILE_TEST_IS_REGULAR) &&
	    !g_file_test(filename, G_FILE_TEST_IS_SYMLINK))
	{
		g_free(backup);
		return TRUE;
	}
	if (!g_file_get_contents(filename, &contents, &length, NULL))
	{
		if (error)
			*error = g_strdup_printf("backup-read: %s",
						 g_strerror(errno));
		g_free(backup);
		return FALSE;
	}
#ifdef XMMS_EQ_STORE_TEST_HOOK
	if (eq_store_backup_hook && !eq_store_backup_hook(filename))
	{
		if (error)
			*error = g_strdup("backup: injected failure");
		g_free(contents);
		g_free(backup);
		errno = EIO;
		return FALSE;
	}
#endif
	ok = eq_store_write_file_atomic(backup, contents, length, error);
	if (!ok && error && *error)
	{
		gchar *detail = g_strdup_printf("backup %s", *error);

		g_free(*error);
		*error = detail;
	}
	g_free(contents);
	g_free(backup);
	return ok;
}
