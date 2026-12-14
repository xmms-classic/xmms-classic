/*  XMMS - Cross-platform multimedia player
 *
 *  With no vis client modules installed anywhere the registry stays
 *  empty; the preferences section renders empty on its own (the page
 *  tests cover the widget side).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>

#include "../xmms/vis_host_plugins.h"

static void test_nothing_installed_lists_nothing(void)
{
	vis_host_plugins_scan();
	g_assert_null(vis_host_plugins_list());
	vis_host_plugins_shutdown();
	g_assert_null(vis_host_plugins_list());
}

int main(int argc, char **argv)
{
	gchar *home = g_dir_make_tmp("xmms-vis-scan-empty-XXXXXX", NULL);
	gint status;

	g_assert_nonnull(home);
	/* Before any GLib call caches it. */
	g_setenv("HOME", home, TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-plugins-empty/nothing-installed",
			test_nothing_installed_lists_nothing);
	status = g_test_run();
	g_rmdir(home);
	g_free(home);
	return status;
}
