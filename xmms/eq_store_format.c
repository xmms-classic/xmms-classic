/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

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
	xmms_cfg_write_float(cfg, (gchar *) section, (gchar *) key, db);
}

gchar *eq_store_backup_path(const gchar * filename)
{
	return g_strconcat(filename, EQ_STORE_BACKUP_SUFFIX, NULL);
}

static gboolean store_parent_sync(const gchar * filename, gchar ** error)
{
	gchar *dir = g_path_get_dirname(filename);
	gint fd = open(dir, O_RDONLY | O_CLOEXEC);
	gboolean ok;
	gint saved;

	g_free(dir);
	if (fd < 0)
	{
		if (error)
			*error = g_strdup_printf("fsync-parent: %s",
						 g_strerror(errno));
		return FALSE;
	}
	ok = fsync(fd) == 0;
	saved = errno;
	close(fd);
	if (!ok && error)
		*error = g_strdup_printf("fsync-parent: %s",
					 g_strerror(saved));
	return ok;
}

gboolean eq_store_write_file_atomic(const gchar * filename,
				    const gchar * contents, gsize length,
				    gchar ** error)
{
	guint mode = 0644;
	struct stat st;
	gchar *temp;
	gint fd;
	const gchar *cursor = contents;
	gsize remaining = length;
	gboolean renamed = FALSE;
	const gchar *failed_op = NULL;
	gint failed_errno = 0;

	if (error)
		*error = NULL;
	if (stat(filename, &st) == 0)
		mode = S_ISREG(st.st_mode) ? (st.st_mode & 07777) : 0644;
	temp = g_strdup_printf("%s.XXXXXX", filename);
	fd = g_mkstemp_full(temp, O_WRONLY | O_CLOEXEC, 0600);
	if (fd < 0)
	{
		failed_op = "temp";
		failed_errno = errno;
		goto fail;
	}
	if (fchmod(fd, (mode_t) mode) != 0)
	{
		failed_op = "chmod";
		failed_errno = errno;
		goto fail;
	}
	while (remaining > 0)
	{
		gssize written = write(fd, cursor, remaining);

		if (written < 0)
		{
			if (errno == EINTR)
				continue;
			failed_op = "write";
			failed_errno = errno;
			goto fail;
		}
		if (written == 0)
		{
			failed_op = "write";
			failed_errno = EIO;
			goto fail;
		}
		cursor += written;
		remaining -= (gsize) written;
	}
	if (fsync(fd) != 0)
	{
		failed_op = "fsync";
		failed_errno = errno;
		goto fail;
	}
	if (close(fd) != 0)
	{
		fd = -1;
		failed_op = "close";
		failed_errno = errno;
		goto fail;
	}
	fd = -1;
	if (rename(temp, filename) != 0)
	{
		failed_op = "rename";
		failed_errno = errno;
		goto fail;
	}
	renamed = TRUE;
	if (!store_parent_sync(filename, error))
	{
		g_free(temp);
		return FALSE;
	}
	g_free(temp);
	return TRUE;

fail:
	if (fd >= 0)
		close(fd);
	if (!renamed)
		unlink(temp);
	if (error)
		*error = g_strdup_printf("%s: %s", failed_op,
					 g_strerror(failed_errno));
	g_free(temp);
	errno = failed_errno;
	return FALSE;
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
