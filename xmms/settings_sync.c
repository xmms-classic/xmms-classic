#include <gio/gio.h>
#include <string.h>

#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "config_save.h"
#include "config_order.h"
#include "prefs_config.h"
#include "settings_sync.h"

static GFileMonitor *sync_monitor;
static gchar *sync_path;
static gchar *sync_basename;
static gboolean sync_running;
static gboolean sync_again;

static void sync_loaded(GObject *source, GAsyncResult *result, gpointer data);

static void sync_load_thread(GTask *task, gpointer source, gpointer data,
			     GCancellable *cancellable)
{
	const gchar *path = data;
	ConfigFile *file;

	(void) source;
	(void) cancellable;
	file = xmms_cfg_open_file((gchar *) path);
	g_task_return_pointer(task, file, NULL);
}

static void sync_schedule(void)
{
	GTask *task;

	if (!sync_monitor)
		return;
	if (sync_running)
	{
		sync_again = TRUE;
		return;
	}
	sync_running = TRUE;
	task = g_task_new(NULL, NULL, sync_loaded, NULL);
	g_task_set_task_data(task, g_strdup(sync_path), g_free);
	g_task_run_in_thread(task, sync_load_thread);
	g_object_unref(task);
}

static void sync_loaded(GObject *source, GAsyncResult *result, gpointer data)
{
	ConfigFile *file;
	GHashTable *orders;
	GList *section_node;

	(void) source;
	(void) data;
	file = g_task_propagate_pointer(G_TASK(result), NULL);
	sync_running = FALSE;
	orders = config_edit_order_journal_read(file);
	if (file && sync_monitor)
	{
		for (section_node = file->sections; section_node;
		     section_node = g_list_next(section_node))
		{
			ConfigSection *section = section_node->data;
			GList *line_node;

			if (g_strcmp0(section->name, "xmms") != 0)
				continue;
			for (line_node = section->lines; line_node;
			     line_node = g_list_next(line_node))
			{
				ConfigLine *line = line_node->data;
				const ConfigEditOrder *order =
					config_edit_order_table_get(
						orders, "xmms", line->key);

				if (order && config_save_order_stale(
					    "xmms", line->key, order))
					continue;
				if (order)
					config_save_observe_order(
						"xmms", line->key, order);
				prefs_config_sync_value("xmms", line->key,
							line->value);
			}
		}
	}
	g_hash_table_destroy(orders);
	if (file)
		xmms_cfg_free(file);
	if (sync_again && sync_monitor)
	{
		sync_again = FALSE;
		sync_schedule();
	}
}

static gboolean sync_name_matches(GFile *file)
{
	gchar *name;
	gboolean matches;

	if (!file)
		return FALSE;
	name = g_file_get_basename(file);
	matches = g_strcmp0(name, sync_basename) == 0 ||
		(g_str_has_prefix(name, sync_basename) &&
		 name[strlen(sync_basename)] == '.');
	g_free(name);
	return matches;
}

static void sync_monitor_changed(GFileMonitor *monitor, GFile *file,
				 GFile *other, GFileMonitorEvent event,
				 gpointer data)
{
	(void) monitor;
	(void) event;
	(void) data;
	if (sync_name_matches(file) || sync_name_matches(other))
		sync_schedule();
}

void settings_sync_start(void)
{
	GFile *directory;
	gchar *dir_path;
	GError *error = NULL;

	if (sync_monitor)
		return;
	{
		gchar *config_path = xmms_user_path("config");

		sync_path = g_strconcat(config_path, ".sync", NULL);
		g_free(config_path);
	}
	sync_basename = g_path_get_basename(sync_path);
	dir_path = g_path_get_dirname(sync_path);
	directory = g_file_new_for_path(dir_path);
	sync_monitor = g_file_monitor_directory(directory, G_FILE_MONITOR_WATCH_MOVES,
						NULL, &error);
	g_object_unref(directory);
	g_free(dir_path);
	if (!sync_monitor)
	{
		if (error)
			g_warning("Unable to watch configuration changes: %s",
				  error->message);
		g_clear_error(&error);
		g_free(sync_path);
		g_free(sync_basename);
		sync_path = NULL;
		sync_basename = NULL;
		return;
	}
	g_file_monitor_set_rate_limit(sync_monitor, 50);
	g_signal_connect(sync_monitor, "changed",
			 G_CALLBACK(sync_monitor_changed), NULL);
	sync_running = FALSE;
	sync_again = FALSE;
}

void settings_sync_stop(void)
{
	if (sync_monitor)
	{
		g_signal_handlers_disconnect_by_data(sync_monitor, NULL);
		g_file_monitor_cancel(sync_monitor);
		g_clear_object(&sync_monitor);
	}
	g_free(sync_path);
	g_free(sync_basename);
	sync_path = NULL;
	sync_basename = NULL;
	sync_running = FALSE;
	sync_again = FALSE;
}
