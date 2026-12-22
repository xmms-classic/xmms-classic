/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_paths.h"

#include <glib/gstdio.h>
#include <string.h>

#include "libxmms/xmms_paths.h"

#define CVR_ASSET_SUBDIR "coverviewerxp"

gchar *cvr_cover_directory_default(void)
{
	return xmms_user_path("Covers");
}

gchar *cvr_lyrics_directory(void)
{
	return xmms_user_path("Lyrics");
}

gchar *cvr_asset_path(const gchar *name)
{
	const gchar *data_override = g_getenv("XMMS_DATA_DIR");
	gchar *path;

	if (data_override && *data_override)
		return g_build_filename(data_override, CVR_ASSET_SUBDIR, name,
					NULL);
#ifdef DATA_DIR
	path = g_build_filename(XMMS_DATA_DIR, CVR_ASSET_SUBDIR, name,
				NULL);
	if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
		return path;
	g_free(path);
#endif
#ifndef XMMS_PORTABLE
#ifdef XMMS_SOURCE_DIR
	path = g_build_filename(XMMS_SOURCE_DIR, "General", "coverviewerxp",
				"assets", name, NULL);
	if (g_file_test(path, G_FILE_TEST_IS_REGULAR))
		return path;
	g_free(path);
#endif
#endif
#ifdef DATA_DIR
	return g_build_filename(XMMS_DATA_DIR, CVR_ASSET_SUBDIR, name, NULL);
#else
	return g_build_filename("coverviewerxp", name, NULL);
#endif
}

gboolean cvr_ensure_dir(const gchar *path)
{
	if (!path || !*path)
		return FALSE;
	return g_mkdir_with_parents(path, 0700) == 0;
}

gchar *cvr_sanitize_component(const gchar *text)
{
	GString *out;
	const guchar *p;
	gchar *result;

	if (!text)
		return g_strdup("unknown");
	out = g_string_new(NULL);
	for (p = (const guchar *) text; *p; p++)
	{
		if (*p < 0x20 || *p == 0x7f || *p == '/' || *p == '\\')
			g_string_append_c(out, '_');
		else
			g_string_append_c(out, (gchar) *p);
	}
	result = g_strstrip(g_string_free(out, FALSE));
	if (!*result)
	{
		g_free(result);
		return g_strdup("unknown");
	}
	return result;
}

gchar *cvr_lyrics_file_path(const gchar *artist, const gchar *title)
{
	gchar *safe_artist = cvr_sanitize_component(artist);
	gchar *safe_title = cvr_sanitize_component(title);
	gchar *name = g_strdup_printf("%s - %s.lrc", safe_artist, safe_title);
	gchar *dir = cvr_lyrics_directory();
	gchar *path = g_build_filename(dir, name, NULL);

	g_free(name);
	g_free(dir);
	g_free(safe_title);
	g_free(safe_artist);
	return path;
}
