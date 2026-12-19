/*  XMMS - Cross-platform multimedia player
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

#include <glib/gstdio.h>

#include "../xmms/eq_presets.h"

static gchar *test_home;

static gchar *preset_path(const gchar * name)
{
	return g_build_filename(test_home, ".xmms", name, NULL);
}

static void test_winamp_defaults_when_file_missing(void)
{
	static const gchar *const names[] = {
		"Classical", "Club", "Dance", "Full Bass & Treble",
		"Full Bass", "Full Treble", "Laptop Speakers/Headphones",
		"Large Hall", "Live", "Party", "Pop", "Reggae", "Rock",
		"Ska", "Soft Rock", "Soft", "Techno"
	};
	EqPresetStore *store;
	const GList *list;
	EqPreset *preset;
	GList *node;
	gchar *path;
	gint i;

	path = preset_path("eq.preset");
	g_remove(path);
	g_free(path);

	store = eqp_store_new();
	eqp_store_load(store);
	list = eqp_store_list(store, FALSE);
	g_assert_cmpint(g_list_length((GList *) list), ==,
			(gint) G_N_ELEMENTS(names));
	for (node = (GList *) list, i = 0; node; node = g_list_next(node), i++)
	{
		preset = node->data;
		g_assert_cmpstr(preset->name, ==, names[i]);
		g_assert_cmpfloat(preset->preamp, ==, 0.0f);
	}
	preset = eqp_store_find(store, FALSE, "Rock");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->bands[0], ==, 8.0f);
	g_assert_cmpfloat(preset->bands[3], ==, -8.0f);
	preset = eqp_store_find(store, FALSE, "Classical");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->bands[6], ==, -7.2f);
	g_assert_null(eqp_store_list(store, TRUE));

	eqp_store_free(store);
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	gchar *dir;
	gchar *path;
	int ret;

	dir = g_dir_make_tmp("xmms-eq-winamp-XXXXXX", &error);
	if (error)
	{
		g_printerr("cannot create temporary home: %s\n", error->message);
		g_error_free(error);
		g_free(dir);
		return 1;
	}
	g_setenv("HOME", dir, TRUE);
	if (g_strcmp0(g_get_home_dir(), dir))
	{
		g_printerr("SKIP: HOME=%s is not the temporary directory\n",
			   g_get_home_dir());
		g_rmdir(dir);
		g_free(dir);
		return 0;
	}
	{
		gchar *xmms_dir = g_build_filename(dir, ".xmms", NULL);

		g_mkdir_with_parents(xmms_dir, 0700);
		g_free(xmms_dir);
	}
	test_home = dir;

	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/eq-winamp-defaults/missing-file",
			test_winamp_defaults_when_file_missing);

	ret = g_test_run();

	path = preset_path("eq.preset");
	g_remove(path);
	g_free(path);
	path = g_build_filename(test_home, ".xmms", NULL);
	g_rmdir(path);
	g_free(path);
	g_rmdir(test_home);
	g_free(test_home);

	return ret;
}
