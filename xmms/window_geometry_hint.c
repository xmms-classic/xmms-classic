/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include "window_geometry.h"

static gchar *hint_key(const gchar *prefix, const gchar *suffix,
		       const gchar *kind)
{
	gchar *base = suffix && *suffix ?
		g_strdup_printf("%s_%s", prefix, suffix) : g_strdup(prefix);
	gchar *key;

	if (strcmp(kind, "monitor") == 0)
	{
		if (strcmp(base, "window") == 0)
			key = g_strdup("window_monitor");
		else
			key = g_strdup_printf("%s_monitor", base);
	}
	else
		key = g_strdup_printf("%s_%s", base, kind);
	g_free(base);
	return key;
}

static gboolean hint_read_pair(ConfigFile *file, const gchar *section,
			       const gchar *kx, const gchar *ky,
			       gint *x, gint *y)
{
	gint vx = 0, vy = 0;

	if (!xmms_cfg_read_int(file, (gchar *) section, (gchar *) kx, &vx) ||
	    !xmms_cfg_read_int(file, (gchar *) section, (gchar *) ky, &vy))
		return FALSE;
	*x = vx;
	*y = vy;
	return TRUE;
}

void window_config_read_hint(ConfigFile *file, const gchar *section,
			     const gchar *prefix, const gchar *suffix,
			     gchar **monitor, gboolean *relative,
			     gint *rel_x, gint *rel_y,
			     gint *hint_x, gint *hint_y, gboolean *hint_valid)
{
	gchar *mk = hint_key(prefix, suffix, "monitor");
	gchar *rkey = hint_key(prefix, suffix, "relative");
	gchar *text = NULL;
	gint rx = 0, ry = 0;

	*monitor = NULL;
	*relative = FALSE;
	if (hint_valid)
		*hint_valid = FALSE;
	if (!xmms_cfg_read_string(file, (gchar *) section, mk, &text))
	{
		g_free(mk);
		g_free(rkey);
		return;
	}
	if (text && *text)
		*monitor = text;
	else
		g_free(text);
	if (xmms_cfg_read_boolean(file, (gchar *) section, rkey, relative) &&
	    *relative && *monitor)
	{
		gchar *xkey = hint_key(prefix, suffix, "rel_x");
		gchar *ykey = hint_key(prefix, suffix, "rel_y");

		if (hint_read_pair(file, section, xkey, ykey, &rx, &ry))
		{
			gchar *hxk = hint_key(prefix, suffix, "hint_x");
			gchar *hyk = hint_key(prefix, suffix, "hint_y");

			*rel_x = rx;
			*rel_y = ry;
			if (hint_x && hint_y && hint_valid)
			{
				gint hx = 0, hy = 0;

				if (hint_read_pair(file, section, hxk, hyk,
						   &hx, &hy))
				{
					*hint_x = hx;
					*hint_y = hy;
					*hint_valid = TRUE;
				}
			}
			g_free(hxk);
			g_free(hyk);
		}
		else
			*relative = FALSE;
		g_free(xkey);
		g_free(ykey);
	}
	g_free(mk);
	g_free(rkey);
}

static void remove_hint_key(ConfigFile *file, const gchar *section,
			    const gchar *key, WindowConfigRemoveFunc remove,
			    gpointer data)
{
	if (remove)
		remove(section, key, data);
	xmms_cfg_remove_key(file, (gchar *) section, (gchar *) key);
}

void window_config_write_hint_tracked(ConfigFile *file, const gchar *section,
				      const gchar *prefix,
				      const gchar *suffix,
				      const gchar *monitor, gboolean relative,
				      gint rel_x, gint rel_y,
				      gint hint_x, gint hint_y,
				      gboolean hint_valid,
				      WindowConfigRemoveFunc remove,
				      gpointer data)
{
	gchar *mk = hint_key(prefix, suffix, "monitor");
	gchar *rk = hint_key(prefix, suffix, "relative");
	gchar *xk = hint_key(prefix, suffix, "rel_x");
	gchar *yk = hint_key(prefix, suffix, "rel_y");
	gchar *hxk = hint_key(prefix, suffix, "hint_x");
	gchar *hyk = hint_key(prefix, suffix, "hint_y");

	if (monitor && *monitor && relative && hint_valid)
	{
		xmms_cfg_write_string(file, (gchar *) section, mk, monitor);
		xmms_cfg_write_boolean(file, (gchar *) section, rk, TRUE);
		xmms_cfg_write_int(file, (gchar *) section, xk, rel_x);
		xmms_cfg_write_int(file, (gchar *) section, yk, rel_y);
		xmms_cfg_write_int(file, (gchar *) section, hxk, hint_x);
		xmms_cfg_write_int(file, (gchar *) section, hyk, hint_y);
	}
	else
	{
		remove_hint_key(file, section, mk, remove, data);
		remove_hint_key(file, section, rk, remove, data);
		remove_hint_key(file, section, xk, remove, data);
		remove_hint_key(file, section, yk, remove, data);
		remove_hint_key(file, section, hxk, remove, data);
		remove_hint_key(file, section, hyk, remove, data);
	}
	g_free(mk);
	g_free(rk);
	g_free(xk);
	g_free(yk);
	g_free(hxk);
	g_free(hyk);
}

void window_config_write_hint(ConfigFile *file, const gchar *section,
			      const gchar *prefix, const gchar *suffix,
			      const gchar *monitor, gboolean relative,
			      gint rel_x, gint rel_y,
			      gint hint_x, gint hint_y, gboolean hint_valid)
{
	window_config_write_hint_tracked(file, section, prefix, suffix,
					 monitor, relative, rel_x, rel_y,
					 hint_x, hint_y, hint_valid, NULL, NULL);
}
