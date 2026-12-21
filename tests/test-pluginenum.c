#include <gmodule.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#include "../xmms/xmms.h"

Config cfg;
GList *disabled_iplugins;
struct InputPluginData *ip_data;
struct OutputPluginData *op_data;
struct EffectPluginData *ep_data;
struct GeneralPluginData *gp_data;
struct VisPluginData *vp_data;

void general_enable_from_stringified_list(gchar *list)
{
}

void vis_enable_from_stringified_list(gchar *list)
{
}

void effect_enable_from_stringified_list(gchar *list)
{
}

gint ctrlsocket_get_session_id(void)
{
	return 0;
}

InputVisType input_get_vis_type(void)
{
	return INPUT_VIS_OFF;
}

void input_add_vis_pcm(int time, AFormat fmt, int nch, int length, void *ptr)
{
}

void playlist_set_info(gchar *title, gint length, gint rate, gint freq, gint nch)
{
}

void input_set_info_text(gchar *text)
{
}

void vis_disable_plugin(VisPlugin *plugin)
{
}

gboolean get_input_playing(void)
{
	return FALSE;
}

void input_stop(void)
{
}

GList *get_general_enabled_list(void)
{
	return NULL;
}

void enable_general_plugin(int i, gboolean enable)
{
}

GList *get_vis_enabled_list(void)
{
	return NULL;
}

void enable_vis_plugin(int i, gboolean enable)
{
}

static gchar *scratch_user_dir;

static void remove_system_fixtures(gchar *system_dir)
{
	gchar *input_dir = g_build_filename(system_dir, "Input", NULL);
	gchar *output_dir = g_build_filename(system_dir, "Output", NULL);
	gchar *input = g_build_filename(input_dir, "libfixture-input.so", NULL);
	gchar *output = g_build_filename(output_dir, "libfixture-output.so",
					 NULL);

	g_remove(input);
	g_remove(output);
	g_rmdir(input_dir);
	g_rmdir(output_dir);
	g_rmdir(system_dir);
	g_free(input);
	g_free(output);
	g_free(input_dir);
	g_free(output_dir);
}

static gchar *copy_fixture_plugin(const gchar *source, const gchar *dir,
				  const gchar *category, const gchar *name)
{
	gchar *category_dir = g_build_filename(dir, category, NULL);
	gchar *dest;
	gchar *contents = NULL;
	gsize length = 0;
	gboolean read_ok;
	gboolean written;

	g_assert_cmpint(g_mkdir_with_parents(category_dir, 0700), ==, 0);
	dest = g_build_filename(category_dir, name, NULL);
	read_ok = g_file_get_contents(source, &contents, &length, NULL);
	g_assert_true(read_ok);
	written = g_file_set_contents(dest, contents, length, NULL);
	g_assert_true(written);
	g_free(contents);
	g_free(category_dir);
	return dest;
}

static gboolean input_list_has_filename(const gchar *filename)
{
	GList *node;

	for (node = ip_data->input_list; node; node = node->next)
	{
		InputPlugin *input = node->data;

		if (g_strcmp0(input->filename, filename) == 0)
			return TRUE;
	}
	return FALSE;
}

static void test_spaces_and_unicode_paths(void)
{
	gchar *root = g_dir_make_tmp("xmms pluginenum üñïçødé-XXXXXX",
				     NULL);
	gchar *plugin_dir;
	gchar *dev_dir;
	gchar *user_dir;
	gchar *source;
	gchar *system_fixture;
	gchar *user_fixture;
	gchar *system_input_dir;
	gchar *user_plugin_dir;
	gchar *user_input_dir;

	g_assert_nonnull(root);
	plugin_dir = g_build_filename(root, "system plugins ü", NULL);
	dev_dir = g_build_filename(root, "dev plugins space", NULL);
	user_dir = g_build_filename(root, "user settings ü", NULL);
	source = g_build_filename(DEV_PLUGIN_DIR, "Input",
				  "libfixture-input.so", NULL);
	g_assert_cmpint(g_mkdir_with_parents(dev_dir, 0700), ==, 0);
	system_fixture = copy_fixture_plugin(source, plugin_dir, "Input",
					     "libfixture-input.so");
	user_fixture = copy_fixture_plugin(source, user_dir, "Plugins/Input",
					   "libuser-input.so");

	g_setenv("XMMS_PLUGIN_DIR", plugin_dir, TRUE);
	g_setenv("XMMS_DEV_PLUGIN_DIR", dev_dir, TRUE);
	g_setenv("XMMS_USER_DIR", user_dir, TRUE);
	cfg.outputplugin = NULL;

	init_plugins();

	g_assert_cmpuint(g_list_length(ip_data->input_list), ==, 2);
	g_assert_true(input_list_has_filename(system_fixture));
	g_assert_true(input_list_has_filename(user_fixture));

	cleanup_plugins();
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_unsetenv("XMMS_DEV_PLUGIN_DIR");
	g_setenv("XMMS_USER_DIR", scratch_user_dir, TRUE);

	system_input_dir = g_path_get_dirname(system_fixture);
	user_input_dir = g_path_get_dirname(user_fixture);
	user_plugin_dir = g_build_filename(user_dir, "Plugins", NULL);
	g_remove(system_fixture);
	g_rmdir(system_input_dir);
	g_rmdir(plugin_dir);
	g_remove(user_fixture);
	g_rmdir(user_input_dir);
	g_rmdir(user_plugin_dir);
	g_rmdir(user_dir);
	g_rmdir(dev_dir);
	g_rmdir(root);
	g_free(user_input_dir);
	g_free(user_plugin_dir);
	g_free(system_input_dir);
	g_free(user_fixture);
	g_free(system_fixture);
	g_free(source);
	g_free(user_dir);
	g_free(dev_dir);
	g_free(plugin_dir);
	g_free(root);
}

static void test_development_plugins_win_over_system_install(void)
{
	gchar *system_dir = g_dir_make_tmp("xmms-pluginenum-system-XXXXXX",
					   NULL);
	gchar *system_input_dir;
	gchar *system_output_dir;
	gchar *system_input;
	gchar *system_output;
	gchar *input_path;
	gchar *output_path;
	InputPlugin *input;
	OutputPlugin *output;
	gboolean written;

	g_assert_nonnull(system_dir);
	system_input_dir = g_build_filename(system_dir, "Input", NULL);
	system_output_dir = g_build_filename(system_dir, "Output", NULL);
	g_mkdir_with_parents(system_input_dir, 0700);
	g_mkdir_with_parents(system_output_dir, 0700);
	system_input = g_build_filename(system_input_dir,
					"libfixture-input.so", NULL);
	system_output = g_build_filename(system_output_dir,
					 "libfixture-output.so", NULL);
	written = g_file_set_contents(system_input, "", 0, NULL);
	g_assert_true(written);
	written = g_file_set_contents(system_output, "", 0, NULL);
	g_assert_true(written);
	g_setenv("XMMS_PLUGIN_DIR", system_dir, TRUE);
	g_unsetenv("XMMS_DEV_PLUGIN_DIR");

	input_path = g_build_filename(DEV_PLUGIN_DIR, "Input",
				      "libfixture-input.so", NULL);
	output_path = g_build_filename(DEV_PLUGIN_DIR, "Output",
				       "libfixture-output.so", NULL);
	cfg.outputplugin = g_strdup(output_path);

	init_plugins();

	g_assert_cmpuint(g_list_length(ip_data->input_list), ==, 1);
	g_assert_cmpuint(g_list_length(op_data->output_list), ==, 1);
	input = ip_data->input_list->data;
	output = op_data->output_list->data;
	g_assert_cmpstr(input->filename, ==, input_path);
	g_assert_cmpstr(output->filename, ==, output_path);
	g_assert_true(op_data->current_output_plugin == output);

	g_unsetenv("XMMS_PLUGIN_DIR");
	remove_system_fixtures(system_dir);
	g_free(system_input);
	g_free(system_output);
	g_free(system_input_dir);
	g_free(system_output_dir);
	g_free(system_dir);
	g_free(cfg.outputplugin);
	cfg.outputplugin = NULL;
	g_free(input_path);
	g_free(output_path);
}

static void test_loads_legacy_build_tree_plugins(void)
{
	gchar *empty_dev = g_dir_make_tmp("xmms-pluginenum-dev-XXXXXX", NULL);
	gchar *input_path;
	gchar *output_path;
	InputPlugin *input;
	OutputPlugin *output;

	g_assert_nonnull(empty_dev);
	g_setenv("XMMS_DEV_PLUGIN_DIR", empty_dev, TRUE);
	g_setenv("XMMS_PLUGIN_DIR", "/nonexistent", TRUE);

	input_path = g_build_filename(BUILD_PLUGIN_DIR, "Input", "legacy",
				      ".libs", "liblegacy-input.so", NULL);
	output_path = g_build_filename(BUILD_PLUGIN_DIR, "Output", "legacy",
				       ".libs", "liblegacy-output.so", NULL);
	cfg.outputplugin = g_strdup(output_path);

	init_plugins();

	g_assert_cmpuint(g_list_length(ip_data->input_list), ==, 1);
	g_assert_cmpuint(g_list_length(op_data->output_list), ==, 1);
	input = ip_data->input_list->data;
	output = op_data->output_list->data;
	g_assert_cmpstr(input->filename, ==, input_path);
	g_assert_cmpstr(output->filename, ==, output_path);
	g_assert_true(op_data->current_output_plugin == output);

	g_unsetenv("XMMS_DEV_PLUGIN_DIR");
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_rmdir(empty_dev);
	g_free(empty_dev);
	g_free(cfg.outputplugin);
	cfg.outputplugin = NULL;
	g_free(input_path);
	g_free(output_path);
}

static void test_load_errors_and_missing_entry_point(void)
{
	gchar *marker_dir = g_dir_make_tmp("xmms-pluginenum-marker-XXXXXX",
					   NULL);
	gchar *marker;
	gchar *errors_dir = g_build_filename(BUILD_PLUGIN_DIR, "errors", NULL);
	gchar *empty_dev = g_build_filename(BUILD_PLUGIN_DIR, "empty-dev",
					    NULL);
	gchar *stderr_path = NULL;
	gchar *contents = NULL;
	gint stderr_fd;
	gint saved_stderr;
	gint dup_result;
	gboolean read_ok;

	g_assert_nonnull(marker_dir);
	marker = g_build_filename(marker_dir, "marker", NULL);
	g_setenv("XMMS_PLUGIN_LIFECYCLE_MARKER", marker, TRUE);
	g_setenv("XMMS_DEV_PLUGIN_DIR", empty_dev, TRUE);
	g_setenv("XMMS_PLUGIN_DIR", errors_dir, TRUE);
	cfg.outputplugin = NULL;

	stderr_fd = g_file_open_tmp("xmms-pluginenum-stderr-XXXXXX",
				    &stderr_path, NULL);
	g_assert_cmpint(stderr_fd, >=, 0);
	saved_stderr = dup(STDERR_FILENO);
	g_assert_cmpint(saved_stderr, >=, 0);
	fflush(stderr);
	dup_result = dup2(stderr_fd, STDERR_FILENO);
	g_assert_cmpint(dup_result, >=, 0);
	close(stderr_fd);

	init_plugins();

	fflush(stderr);
	dup_result = dup2(saved_stderr, STDERR_FILENO);
	g_assert_cmpint(dup_result, >=, 0);
	close(saved_stderr);

	g_assert_cmpuint(g_list_length(ip_data->input_list), ==, 0);
	g_assert_cmpuint(g_list_length(op_data->output_list), ==, 0);
	read_ok = g_file_get_contents(stderr_path, &contents, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_nonnull(strstr(contents, "garbage.so"));
	g_free(contents);
	contents = NULL;

	read_ok = g_file_get_contents(marker, &contents, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_cmpstr(contents, ==, "no-entry\n");
	g_free(contents);
	contents = NULL;

	cleanup_plugins();

	read_ok = g_file_get_contents(marker, &contents, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_cmpstr(contents, ==, "no-entry\n");

	g_unsetenv("XMMS_PLUGIN_LIFECYCLE_MARKER");
	g_unsetenv("XMMS_DEV_PLUGIN_DIR");
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_remove(stderr_path);
	g_remove(marker);
	g_rmdir(marker_dir);
	g_free(contents);
	g_free(stderr_path);
	g_free(errors_dir);
	g_free(empty_dev);
	g_free(marker);
	g_free(marker_dir);
}

static void test_module_lifetime_cleanup(void)
{
	gchar *marker_dir = g_dir_make_tmp("xmms-pluginenum-marker-XXXXXX",
					   NULL);
	gchar *marker;
	gchar *lifecycle_dir = g_build_filename(BUILD_PLUGIN_DIR,
						"lifecycle", NULL);
	gchar *empty_dev = g_build_filename(BUILD_PLUGIN_DIR, "empty-dev",
					    NULL);
	gchar *contents = NULL;
	InputPlugin *input;
	gpointer symbol = NULL;
	gboolean marker_exists;
	gboolean read_ok;

	g_assert_nonnull(marker_dir);
	marker = g_build_filename(marker_dir, "marker", NULL);
	g_setenv("XMMS_PLUGIN_LIFECYCLE_MARKER", marker, TRUE);
	g_setenv("XMMS_DEV_PLUGIN_DIR", empty_dev, TRUE);
	g_setenv("XMMS_PLUGIN_DIR", lifecycle_dir, TRUE);
	cfg.outputplugin = NULL;

	init_plugins();

	g_assert_cmpuint(g_list_length(ip_data->input_list), ==, 1);
	g_assert_cmpuint(g_list_length(op_data->output_list), ==, 0);
	input = ip_data->input_list->data;
	g_assert_nonnull(input->handle);
	g_assert_true(g_module_symbol((GModule *) input->handle,
				      "get_iplugin_info", &symbol));
	g_assert_nonnull(symbol);
	g_assert_cmpstr(input->description, ==, "lifecycle fixture input");
	marker_exists = g_file_test(marker, G_FILE_TEST_EXISTS);
	g_assert_false(marker_exists);

	cleanup_plugins();

	read_ok = g_file_get_contents(marker, &contents, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_cmpstr(contents, ==, "lifecycle\n");

	g_unsetenv("XMMS_PLUGIN_LIFECYCLE_MARKER");
	g_unsetenv("XMMS_DEV_PLUGIN_DIR");
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_remove(marker);
	g_rmdir(marker_dir);
	g_free(contents);
	g_free(lifecycle_dir);
	g_free(empty_dev);
	g_free(marker);
	g_free(marker_dir);
}

int main(int argc, char **argv)
{
	gint status;

	scratch_user_dir = g_dir_make_tmp("xmms-pluginenum-user-XXXXXX",
					  NULL);
	g_assert_nonnull(scratch_user_dir);
	g_setenv("XMMS_USER_DIR", scratch_user_dir, TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/pluginenum/development-root-over-system",
			test_development_plugins_win_over_system_install);
	g_test_add_func("/pluginenum/legacy-build-tree",
			test_loads_legacy_build_tree_plugins);
	g_test_add_func("/pluginenum/load-errors-and-missing-entry",
			test_load_errors_and_missing_entry_point);
	g_test_add_func("/pluginenum/module-lifetime-cleanup",
			test_module_lifetime_cleanup);
	g_test_add_func("/pluginenum/spaces-and-unicode-paths",
			test_spaces_and_unicode_paths);

	status = g_test_run();
	g_rmdir(scratch_user_dir);
	g_free(scratch_user_dir);
	return status;
}
