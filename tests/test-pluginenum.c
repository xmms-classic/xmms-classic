#include <glib.h>
#include <glib/gstdio.h>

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

	status = g_test_run();
	g_rmdir(scratch_user_dir);
	g_free(scratch_user_dir);
	return status;
}
