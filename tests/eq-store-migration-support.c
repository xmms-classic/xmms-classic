/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include <glib/gstdio.h>

#include "xmms/xmms.h"
#include "xmms/skin.h"
#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/output.h"
#include "xmms/outputplugin.h"
#include "xmms/playlist.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_presets.h"
#include "xmms/eq_store_format.h"
#include "cvr_default.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "eq-store-migration-support.h"

Config cfg;
void skinnedwin_layout_sync(void)
{
}

gboolean input_set_eq_db(int on, float preamp, const float *bands)
{
	(void) on;
	(void) preamp;
	(void) bands;
	return TRUE;
}
GList *disabled_iplugins;
gboolean xmms_first_run = FALSE;
gboolean playlist_font_scale_from_config = FALSE;
gchar *plugin_dir_list[] = { NULL, NULL };
Skin *skin;

static gchar *mock_general_list;
static OutputPlugin *mock_output_plugin;

gchar *output_plugin_resolve_default(const gchar *configured,
				     const gchar *output_plugin_dir)
{
	(void) output_plugin_dir;
	return configured ? g_strdup(configured) : NULL;
}

OutputPlugin *get_current_output_plugin(void)
{
	return mock_output_plugin;
}

gchar *general_stringify_enabled_list(void)
{
	return mock_general_list ? g_strdup(mock_general_list) : NULL;
}

gchar *vis_stringify_enabled_list(void)
{
	return NULL;
}

gchar *effect_stringify_enabled_list(void)
{
	return NULL;
}

gint get_playlist_position(void)
{
	return 0;
}

gboolean playlist_save(char *filename, gboolean is_pls)
{
	(void) filename;
	(void) is_pls;
	return TRUE;
}

gchar *runtime_root;

void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;

	if (dir)
	{
		while ((name = g_dir_read_name(dir)) != NULL)
		{
			gchar *child = g_build_filename(path, name, NULL);

			if (g_file_test(child, G_FILE_TEST_IS_DIR) &&
			    !g_file_test(child, G_FILE_TEST_IS_SYMLINK))
				remove_tree(child);
			else
				g_remove(child);
			g_free(child);
		}
		g_dir_close(dir);
	}
	g_rmdir(path);
}

gchar *setup_profile(const gchar *name)
{
	gchar *dir = g_build_filename(runtime_root, name, NULL);

	g_mkdir_with_parents(dir, 0700);
	g_setenv("XMMS_USER_DIR", dir, TRUE);
	mock_general_list = NULL;
	mock_output_plugin = NULL;
	cvr_default_state_reset();
	if (skin)
	{
		g_free(skin->path);
		g_free(skin);
	}
	skin = g_new0(Skin, 1);
	return dir;
}

void teardown_profile(gchar *dir)
{
	remove_tree(dir);
	g_free(dir);
	g_unsetenv("XMMS_USER_DIR");
}

gchar *profile_path(const gchar *dir, const gchar *name)
{
	return g_build_filename(dir, name, NULL);
}

void write_text(const gchar *path, const gchar *text)
{
	gboolean ok = g_file_set_contents(path, text, -1, NULL);

	g_assert_true(ok);
}

gchar *read_text(const gchar *path)
{
	gchar *text = NULL;
	gboolean ok = g_file_get_contents(path, &text, NULL, NULL);

	g_assert_true(ok);
	return text;
}

gchar *backup_path(const gchar *path)
{
	return g_strconcat(path, EQ_STORE_BACKUP_SUFFIX, NULL);
}
