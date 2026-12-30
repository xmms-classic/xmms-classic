/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "configupdate_internal.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "xmms_paths.h"

static GMutex handler_lock;
static XmmsCfgChangeHandler change_handler;
static gpointer change_handler_data;

void xmms_cfg_set_change_handler(XmmsCfgChangeHandler handler, gpointer data)
{
	g_mutex_lock(&handler_lock);
	change_handler = handler;
	change_handler_data = data;
	g_mutex_unlock(&handler_lock);
}

static gboolean valid_changes(const XmmsCfgChange *changes, guint n_changes)
{
	guint i;

	if (n_changes > 0 && !changes)
		return FALSE;
	for (i = 0; i < n_changes; i++)
	{
		if (!changes[i].section || !changes[i].section[0] ||
		    !changes[i].key || !changes[i].key[0])
			return FALSE;
	}
	return TRUE;
}

static gchar *serialize_config(ConfigFile *cfg, gsize *length)
{
	GString *out = g_string_new(NULL);
	GList *section_node;

	for (section_node = cfg->sections; section_node;
	     section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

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
	*length = out->len;
	return g_string_free(out, FALSE);
}

static gboolean fsync_parent(const gchar *filename)
{
	gchar *dir = g_path_get_dirname(filename);
	gint fd = open(dir, O_RDONLY | O_CLOEXEC);
	gboolean ok;

	g_free(dir);
	if (fd < 0)
		return FALSE;
	ok = fsync(fd) == 0;
	if (close(fd) != 0)
		ok = FALSE;
	return ok;
}

static gboolean write_atomic(const gchar *path, const gchar *buffer,
			     gsize length)
{
	struct stat st;
	guint mode = 0644;
	gchar *temp;
	gint fd;
	gsize done = 0;
	gboolean ok = FALSE;

	if (stat(path, &st) == 0)
		mode = S_ISREG(st.st_mode) ? (st.st_mode & 07777) : 0644;
	temp = g_strdup_printf("%s.XXXXXX", path);
	fd = g_mkstemp_full(temp, O_WRONLY | O_CLOEXEC, 0600);
	if (fd < 0)
	{
		g_free(temp);
		return FALSE;
	}
	if (fchmod(fd, (mode_t) mode) != 0)
		goto out;
	while (done < length)
	{
		gssize written = write(fd, buffer + done, length - done);

		if (written < 0)
		{
			if (errno == EINTR)
				continue;
			goto out;
		}
		if (written == 0)
			goto out;
		done += (gsize) written;
	}
	if (fsync(fd) != 0)
		goto out;
	close(fd);
	fd = -1;
	if (rename(temp, path) != 0)
		goto out;
	ok = fsync_parent(path);
out:
	if (fd >= 0)
		close(fd);
	if (!ok)
		g_unlink(temp);
	g_free(temp);
	return ok;
}

static gboolean apply_fallback(const XmmsCfgChange *changes, guint n_changes)
{
	gchar *path;
	struct stat st;
	ConfigFile *cfg;
	gchar *buffer;
	gsize length = 0;
	gboolean exists;
	gboolean ok;
	guint i;

	path = xmms_user_path("config");
	xmms_cfg_lock_file();
	exists = lstat(path, &st) == 0;
	if (!exists && errno != ENOENT)
	{
		xmms_cfg_unlock_file();
		g_free(path);
		return FALSE;
	}
	cfg = xmms_cfg_open_file(path);
	if (!cfg && exists)
	{
		xmms_cfg_unlock_file();
		g_free(path);
		return FALSE;
	}
	if (!cfg)
		cfg = xmms_cfg_new();
	for (i = 0; i < n_changes; i++)
	{
		if (changes[i].value)
			xmms_cfg_write_string(cfg,
					      (gchar *) changes[i].section,
					      (gchar *) changes[i].key,
					      (gchar *) changes[i].value);
		else
			xmms_cfg_remove_key(cfg,
					    (gchar *) changes[i].section,
					    (gchar *) changes[i].key);
	}
	buffer = serialize_config(cfg, &length);
	ok = write_atomic(path, buffer, length);
	g_free(buffer);
	xmms_cfg_free(cfg);
	xmms_cfg_unlock_file();
	g_free(path);
	return ok;
}

gboolean xmms_cfg_apply_default_changes(const XmmsCfgChange *changes,
					guint n_changes)
{
	XmmsCfgChangeHandler handler;
	gpointer data;

	if (!valid_changes(changes, n_changes))
		return FALSE;
	if (n_changes == 0)
		return TRUE;
	g_mutex_lock(&handler_lock);
	handler = change_handler;
	data = change_handler_data;
	g_mutex_unlock(&handler_lock);
	if (handler)
		return handler(changes, n_changes, data);
	return apply_fallback(changes, n_changes);
}
