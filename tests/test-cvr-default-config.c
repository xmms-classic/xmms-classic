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

#include "xmms/xmms.h"
#include "xmms/skin.h"
#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/output.h"
#include "xmms/outputplugin.h"
#include "xmms/playlist.h"
#include "cvr_default.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"

#include <glib/gstdio.h>
#include <string.h>

Config cfg;
void skinnedwin_layout_sync(void)
{
}
gboolean input_set_eq_db(int on, float preamp, const float *bands)
{
	(void) on; (void) preamp; (void) bands;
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
	g_error("save_config must not save the playlist");
	return FALSE;
}

static void write_user_config(const gchar *dir, const gchar *contents)
{
	gchar *path = g_build_filename(dir, "config", NULL);
	gboolean written;
	gint made = g_mkdir_with_parents(dir, 0700);

	g_assert_cmpint(made, ==, 0);
	written = g_file_set_contents(path, contents, -1, NULL);
	g_assert_true(written);
	g_free(path);
}

static ConfigFile *open_user_config(const gchar *dir)
{
	gchar *path = g_build_filename(dir, "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);

	g_assert_nonnull(file);
	g_free(path);
	return file;
}

static gboolean read_marker(const gchar *dir, gboolean *present)
{
	ConfigFile *file = open_user_config(dir);
	gboolean value = FALSE;

	*present = xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					 CVR_DEFAULT_MARKER_KEY, &value);
	xmms_cfg_free(file);
	return value;
}

static gchar *read_gplugin_key(const gchar *dir)
{
	ConfigFile *file = open_user_config(dir);
	gchar *value = NULL;

	xmms_cfg_read_string(file, "xmms", "enabled_gplugins", &value);
	xmms_cfg_free(file);
	return value;
}

static void simulate_runtime_loader(void)
{
	g_free(mock_general_list);
	mock_general_list = g_strdup(cfg.enabled_gplugins);
}

static void setup_fixture(void)
{
	gchar *dir = g_dir_make_tmp("xmms-cvr-default-XXXXXX", NULL);

	g_assert_nonnull(dir);
	g_setenv("XMMS_USER_DIR", dir, TRUE);
	g_free(mock_general_list);
	mock_general_list = NULL;
	mock_output_plugin = NULL;
	xmms_first_run = FALSE;
	cvr_default_state_reset();
	if (skin)
	{
		g_free(skin->path);
		g_free(skin);
	}
	skin = g_new0(Skin, 1);
	g_free(dir);
}

static gchar *current_user_dir(void)
{
	return g_strdup(g_getenv("XMMS_USER_DIR"));
}

static void remove_dir_recursive(gchar *dir)
{
	GDir *handle = g_dir_open(dir, 0, NULL);
	const gchar *name;

	if (handle)
	{
		while ((name = g_dir_read_name(handle)) != NULL)
		{
			gchar *child = g_build_filename(dir, name, NULL);

			if (g_file_test(child, G_FILE_TEST_IS_DIR) &&
			    !g_file_test(child, G_FILE_TEST_IS_SYMLINK))
				remove_dir_recursive(child);
			else
				g_remove(child);
			g_free(child);
		}
		g_dir_close(handle);
	}
	g_rmdir(dir);
}

static void teardown_fixture(gchar *dir)
{
	remove_dir_recursive(dir);
	g_free(dir);
	g_unsetenv("XMMS_USER_DIR");
	g_free(mock_general_list);
	mock_general_list = NULL;
	mock_output_plugin = NULL;
}

static void save_config_now(void)
{
	save_config();
	g_assert_true(config_save_flush());
}

static void test_pure_plugin_list_matching(void)
{
	gchar *dir;

	setup_fixture();
	dir = current_user_dir();
	g_assert_false(cvr_default_plugin_listed(NULL));
	g_assert_false(cvr_default_plugin_listed(""));
	g_assert_false(cvr_default_plugin_listed("libir.so,libcoverviewerxp2.so"));
	g_assert_true(cvr_default_plugin_listed("libcoverviewerxp.so"));
	g_assert_true(cvr_default_plugin_listed("libir.so,libcoverviewerxp.so"));

	gchar *added = cvr_default_list_add(NULL);
	g_assert_cmpstr(added, ==, CVR_DEFAULT_PLUGIN_BASENAME);
	g_free(added);
	added = cvr_default_list_add("libir.so");
	g_assert_cmpstr(added, ==, "libir.so,libcoverviewerxp.so");
	g_free(added);

	CvrDefaultDecision d = cvr_default_decide(FALSE, TRUE, NULL);
	g_assert_true(d.marker_applied);
	g_assert_false(d.add_to_enabled);
	g_assert_false(d.save_pending);

	d = cvr_default_decide(FALSE, FALSE, "libir.so");
	g_assert_true(d.marker_applied);
	g_assert_true(d.add_to_enabled);
	g_assert_true(d.save_pending);

	d = cvr_default_decide(FALSE, FALSE, "libcoverviewerxp.so");
	g_assert_true(d.marker_applied);
	g_assert_false(d.add_to_enabled);
	g_assert_true(d.save_pending);
	teardown_fixture(dir);
}

static void test_fresh_config_defaults_and_first_save(void)
{
	setup_fixture();
	gchar *dir = current_user_dir();
	gchar *list;
	gboolean present = FALSE, value;

	read_config();
	g_assert_true(xmms_first_run);
	g_assert_true(cvr_default_plugin_listed(cfg.enabled_gplugins));
	g_assert_false(cvr_default_take_save_pending());
	g_assert_true(cvr_default_marker_applied());
	list = read_gplugin_key(dir);
	g_assert_cmpstr(list, ==, CVR_DEFAULT_PLUGIN_BASENAME);
	g_free(list);
	value = read_marker(dir, &present);
	g_assert_true(present);
	g_assert_true(value);

	simulate_runtime_loader();
	save_config_now();
	value = read_marker(dir, &present);
	g_assert_true(present && value);
	list = read_gplugin_key(dir);
	g_assert_nonnull(list);
	g_assert_true(cvr_default_plugin_listed(list));
	g_free(list);

	ConfigFile *file = open_user_config(dir);
	gboolean online = TRUE;
	gboolean online_present = xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
							"lyrics_online_fetch",
							&online);
	g_assert_false(online_present && online);
	xmms_cfg_free(file);
	teardown_fixture(dir);
}

static void test_output_plugin_saved_as_basename(void)
{
	OutputPlugin plugin = { 0 };
	ConfigFile *file;
	gchar *value = NULL;
	gchar *dir;

	setup_fixture();
	dir = current_user_dir();
	read_config();
	plugin.filename = "/nonexistent/plugins/Output/libOSS.so";
	mock_output_plugin = &plugin;
	save_config_now();
	file = open_user_config(dir);
	g_assert_true(xmms_cfg_read_string(file, "xmms", "output_plugin",
					   &value));
	g_assert_cmpstr(value, ==, "libOSS.so");
	g_free(value);
	xmms_cfg_free(file);
	mock_output_plugin = NULL;
	teardown_fixture(dir);
}

static void test_upgrade_enables_once_and_saves_marker(void)
{
	setup_fixture();
	gchar *dir = current_user_dir();
	gchar *list;
	gboolean present = FALSE, value;

	write_user_config(dir,
			  "[xmms]\nenabled_gplugins=libir.so\n"
			  "[unrelated]\nkeep_me=42\n");
	read_config();
	g_assert_false(xmms_first_run);
	g_assert_nonnull(cfg.enabled_gplugins);
	g_assert_true(cvr_default_plugin_listed(cfg.enabled_gplugins));
	g_assert_nonnull(strstr(cfg.enabled_gplugins, "libir.so"));
	g_assert_true(cvr_default_take_save_pending());
	g_assert_false(cvr_default_take_save_pending());

	simulate_runtime_loader();
	g_assert_true(cvr_default_take_save_pending() == FALSE);
	save_config_now();

	value = read_marker(dir, &present);
	g_assert_true(present && value);
	list = read_gplugin_key(dir);
	g_assert_true(cvr_default_plugin_listed(list));
	g_assert_nonnull(strstr(list, "libir.so"));
	g_free(list);

	ConfigFile *file = open_user_config(dir);
	gint keep = 0;
	g_assert_true(xmms_cfg_read_int(file, "unrelated", "keep_me", &keep));
	g_assert_cmpint(keep, ==, 42);
	xmms_cfg_free(file);
	teardown_fixture(dir);
}

static void test_upgrade_prior_closer_preserves_position_and_includes_cvr(void)
{
	setup_fixture();
	gchar *dir = current_user_dir();
	gboolean present = FALSE, value;

	write_user_config(dir,
			  "[xmms]\nplayer_x=100\n"
			  "[coverviewerxp]\nwindow_x=640\nwindow_y=350\n"
			  "window_width=400\nwindow_height=300\n");
	read_config();
	g_assert_false(xmms_first_run);
	g_assert_true(cvr_default_plugin_listed(cfg.enabled_gplugins));
	g_assert_true(cvr_default_take_save_pending());
	simulate_runtime_loader();
	save_config_now();

	value = read_marker(dir, &present);
	g_assert_true(present && value);

	ConfigFile *file = open_user_config(dir);
	gint x = 0, y = 0, w = 0;
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_x", &x);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_y", &y);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &w);
	g_assert_cmpint(x, ==, 640);
	g_assert_cmpint(y, ==, 350);
	g_assert_cmpint(w, ==, 400);
	gboolean online = TRUE;
	gboolean online_present = xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
							"lyrics_online_fetch",
							&online);
	g_assert_false(online_present && online);
	xmms_cfg_free(file);
	teardown_fixture(dir);
}

static void test_upgrade_already_enabled_untouched_but_marked(void)
{
	setup_fixture();
	gchar *dir = current_user_dir();
	gchar *list;
	gboolean present = FALSE, value;

	write_user_config(dir,
			  "[xmms]\nenabled_gplugins=libcoverviewerxp.so,libir.so\n"
			  "[coverviewerxp]\nwindow_x=111\nwindow_y=222\n"
			  "window_width=375\n");
	read_config();
	g_assert_false(xmms_first_run);
	g_assert_cmpstr(cfg.enabled_gplugins, ==,
			"libcoverviewerxp.so,libir.so");
	g_assert_true(cvr_default_take_save_pending());
	g_assert_false(cvr_default_auto_enabled());
	simulate_runtime_loader();
	save_config_now();

	value = read_marker(dir, &present);
	g_assert_true(present && value);
	list = read_gplugin_key(dir);
	g_assert_cmpstr(list, ==, "libcoverviewerxp.so,libir.so");
	g_free(list);

	ConfigFile *file = open_user_config(dir);
	gint x = 0, w = 0;
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_x", &x);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &w);
	g_assert_cmpint(x, ==, 111);
	g_assert_cmpint(w, ==, 375);
	xmms_cfg_free(file);
	teardown_fixture(dir);
}

static void test_marker_true_never_resurrects_without_gplugin_key(void)
{
	setup_fixture();
	gchar *dir = current_user_dir();
	gchar *list;
	gboolean present = FALSE, value;

	write_user_config(dir, "[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n");
	read_config();
	g_assert_false(xmms_first_run);
	g_assert_null(cfg.enabled_gplugins);
	g_assert_false(cvr_default_take_save_pending());
	simulate_runtime_loader();
	save_config_now();

	value = read_marker(dir, &present);
	g_assert_true(present && value);
	list = read_gplugin_key(dir);
	g_assert_null(list);

	read_config();
	g_assert_null(cfg.enabled_gplugins);
	g_assert_false(cvr_default_take_save_pending());
	g_assert_true(cvr_default_marker_applied());
	teardown_fixture(dir);
}

static void test_separate_user_dirs_migrate_independently(void)
{
	setup_fixture();
	gchar *base = current_user_dir();
	gchar *dir_a = g_build_filename(base, "profile-a", NULL);
	gchar *dir_b = g_build_filename(base, "profile-b", NULL);
	gboolean present = FALSE, value;

	write_user_config(dir_a, "[xmms]\nplayer_x=11\n");
	write_user_config(dir_b, "[xmms]\nplayer_x=22\n");

	g_setenv("XMMS_USER_DIR", dir_a, TRUE);
	read_config();
	g_assert_true(cvr_default_take_save_pending());
	simulate_runtime_loader();
	save_config_now();
	value = read_marker(dir_a, &present);
	g_assert_true(present && value);

	present = FALSE;
	value = read_marker(dir_b, &present);
	g_assert_false(present);
	g_assert_false(value);

	g_setenv("XMMS_USER_DIR", dir_b, TRUE);
	read_config();
	g_assert_true(cvr_default_take_save_pending());
	simulate_runtime_loader();
	save_config_now();
	value = read_marker(dir_b, &present);
	g_assert_true(present && value);

	gchar *base_dir = g_path_get_dirname(dir_a);

	remove_dir_recursive(base_dir);
	g_free(base_dir);
	g_free(dir_a);
	g_free(dir_b);
	g_free(base);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/cvr-default/pure-plugin-list-matching",
			test_pure_plugin_list_matching);
	g_test_add_func("/cvr-default/fresh-config-defaults-and-first-save",
			test_fresh_config_defaults_and_first_save);
	g_test_add_func("/cvr-default/output-plugin-basename",
			test_output_plugin_saved_as_basename);
	g_test_add_func("/cvr-default/upgrade-enables-once-and-saves-marker",
			test_upgrade_enables_once_and_saves_marker);
	g_test_add_func("/cvr-default/upgrade-prior-closer-included",
			test_upgrade_prior_closer_preserves_position_and_includes_cvr);
	g_test_add_func("/cvr-default/upgrade-already-enabled-untouched",
			test_upgrade_already_enabled_untouched_but_marked);
	g_test_add_func("/cvr-default/marker-true-no-resurrection-absent-key",
			test_marker_true_never_resurrects_without_gplugin_key);

	g_test_add_func("/cvr-default/separate-user-dirs-independent",
			test_separate_user_dirs_migrate_independently);
	return g_test_run();
}
