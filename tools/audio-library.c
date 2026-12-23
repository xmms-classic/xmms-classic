#include "audio-library.h"
#include "xmms/plugin.h"

#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <gmodule.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define DEFAULT_TIMEOUT_MS 30000

typedef struct
{
	gint status;
} ChildResult;

extern void xmms_usleep(gint usec);

#include "audio-library-child.h"

void audio_library_request_cancel(AudioLibraryCancel *cancel)
{
	if (cancel)
		g_atomic_int_set(&cancel->requested, 1);
}

gboolean audio_library_cancelled(const AudioLibraryCancel *cancel)
{
	return cancel && g_atomic_int_get(&cancel->requested);
}

const char *audio_library_outcome_name(AudioLibraryOutcome outcome)
{
	switch (outcome)
	{
	case AUDIO_LIBRARY_FULLY_DECODED:
		return "fully_decoded";
	case AUDIO_LIBRARY_UNSUPPORTED:
		return "unsupported";
	case AUDIO_LIBRARY_METADATA_FAILURE:
		return "metadata_failures";
	case AUDIO_LIBRARY_DECODE_ERROR:
		return "decode_errors";
	case AUDIO_LIBRARY_STALL:
		return "stalls";
	case AUDIO_LIBRARY_CANCELLED:
		return "cancelled";
	}
	return "decode_errors";
}

static void plugin_error(const gchar *path, GError **error)
{
	g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_IO,
		    "cannot load input plugin %s: %s", path,
		    g_module_error() ? g_module_error() : "unknown error");
}

static gint string_compare(gconstpointer a, gconstpointer b)
{
	return g_strcmp0(*(const char *const *) a, *(const char *const *) b);
}

static gint plugin_compare(gconstpointer a, gconstpointer b)
{
	const LoadedPlugin *pa = *(LoadedPlugin *const *) a;
	const LoadedPlugin *pb = *(LoadedPlugin *const *) b;
	const gchar *da = pa->plugin->description ? pa->plugin->description : "";
	const gchar *db = pb->plugin->description ? pb->plugin->description : "";

	return g_ascii_strcasecmp(da, db);
}

static gboolean load_one_plugin(const gchar *path, GPtrArray *plugins,
				GError **error)
{
	gpointer symbol = NULL;
	InputPlugin *(*info)(void) = NULL;
	GModule *module = g_module_open(path, G_MODULE_BIND_LOCAL);

	if (!module)
	{
		plugin_error(path, error);
		return FALSE;
	}
	if (!g_module_symbol(module, "get_iplugin_info", &symbol) || !symbol)
	{
		g_module_close(module);
		return TRUE;
	}
	info = (InputPlugin *(*)(void)) symbol;
	InputPlugin *plugin = info();
	if (!plugin || !plugin->is_our_file || !plugin->play_file)
	{
		g_module_close(module);
		return TRUE;
	}
	LoadedPlugin *loaded = g_new0(LoadedPlugin, 1);
	loaded->module = module;
	loaded->plugin = plugin;
	loaded->path = g_strdup(path);
	g_ptr_array_add(plugins, loaded);
	return TRUE;
}

static gboolean load_plugins(const AudioLibraryOptions *options,
			     GPtrArray *plugins, GError **error)
{
	for (guint i = 0; i < options->n_plugin_dirs; i++)
	{
		const gchar *dir_path = options->plugin_dirs[i];
		GDir *dir = g_dir_open(dir_path, 0, error);
		GPtrArray *names;
		const gchar *name;

		if (!dir)
			return FALSE;
		names = g_ptr_array_new_with_free_func(g_free);
		while ((name = g_dir_read_name(dir)))
		{
			if (g_str_has_suffix(name, ".so"))
				g_ptr_array_add(names, g_strdup(name));
		}
		g_dir_close(dir);
		g_ptr_array_sort(names, string_compare);
		for (guint n = 0; n < names->len; n++)
		{
			gchar *path = g_build_filename(
				dir_path, g_ptr_array_index(names, n), NULL);
			GStatBuf st;
			gboolean ok = TRUE;

			if (g_lstat(path, &st) == 0 && S_ISREG(st.st_mode))
				ok = load_one_plugin(path, plugins, error);
			g_free(path);
			if (!ok)
			{
				g_ptr_array_unref(names);
				return FALSE;
			}
		}
		g_ptr_array_unref(names);
	}
	g_ptr_array_sort(plugins, plugin_compare);
	for (guint i = 0; i < plugins->len; i++)
	{
		InputPlugin *plugin = ((LoadedPlugin *) g_ptr_array_index(
			plugins, i))->plugin;
		if (plugin->init)
			plugin->init();
	}
	return TRUE;
}

static AudioLibraryOutcome validate_file(const gchar *path,
					 GPtrArray *plugins,
					 guint timeout_ms,
					 const AudioLibraryCancel *cancel)
{
	int fds[2];
	ChildResult result = { .status = AUDIO_LIBRARY_DECODE_ERROR };
	pid_t pid;
	int status = 0;
	gint64 deadline;

	if (pipe(fds) != 0)
		return AUDIO_LIBRARY_DECODE_ERROR;
	pid = fork();
	if (pid < 0)
	{
		close(fds[0]);
		close(fds[1]);
		return AUDIO_LIBRARY_DECODE_ERROR;
	}
	if (pid == 0)
	{
		ChildResult child;
		ssize_t written;

		close(fds[0]);
		child.status = (gint) audio_library_child_validate(path, plugins);
		written = write(fds[1], &child, sizeof child);
		(void) written;
		close(fds[1]);
		_exit(0);
	}
	close(fds[1]);
	if (!timeout_ms)
		timeout_ms = DEFAULT_TIMEOUT_MS;
	deadline = g_get_monotonic_time() + (gint64) timeout_ms * 1000;
	for (;;)
	{
		pid_t waited = waitpid(pid, &status, WNOHANG);

		if (waited == pid)
			break;
		if (waited < 0 && errno != EINTR)
		{
			kill(pid, SIGKILL);
			waitpid(pid, &status, 0);
			close(fds[0]);
			return AUDIO_LIBRARY_DECODE_ERROR;
		}
		if (audio_library_cancelled(cancel))
		{
			kill(pid, SIGKILL);
			waitpid(pid, &status, 0);
			close(fds[0]);
			return AUDIO_LIBRARY_CANCELLED;
		}
		if (g_get_monotonic_time() >= deadline)
		{
			kill(pid, SIGKILL);
			waitpid(pid, &status, 0);
			close(fds[0]);
			return AUDIO_LIBRARY_STALL;
		}
		g_usleep(2000);
	}
	ssize_t got = read(fds[0], &result, sizeof result);

	close(fds[0]);
	if (got != (ssize_t) sizeof result || !WIFEXITED(status) ||
	    WEXITSTATUS(status) != 0)
		return AUDIO_LIBRARY_DECODE_ERROR;
	return (AudioLibraryOutcome) result.status;
}

static void count_outcome(AudioLibraryReport *report,
			  AudioLibraryOutcome outcome)
{
	switch (outcome)
	{
	case AUDIO_LIBRARY_FULLY_DECODED:
		report->fully_decoded++;
		break;
	case AUDIO_LIBRARY_UNSUPPORTED:
		report->unsupported++;
		break;
	case AUDIO_LIBRARY_METADATA_FAILURE:
		report->metadata_failures++;
		break;
	case AUDIO_LIBRARY_DECODE_ERROR:
		report->decode_errors++;
		break;
	case AUDIO_LIBRARY_STALL:
		report->stalls++;
		break;
	case AUDIO_LIBRARY_CANCELLED:
		report->cancelled++;
		break;
	}
}

static gboolean walk_dir(const gchar *dir_path, GPtrArray *plugins,
			 guint timeout_ms, const AudioLibraryCancel *cancel,
			 AudioLibraryReport *report)
{
	GDir *dir = g_dir_open(dir_path, 0, NULL);
	GPtrArray *names;
	const gchar *name;

	if (!dir)
		return FALSE;
	names = g_ptr_array_new_with_free_func(g_free);
	while ((name = g_dir_read_name(dir)))
		g_ptr_array_add(names, g_strdup(name));
	g_dir_close(dir);
	g_ptr_array_sort(names, string_compare);
	for (guint i = 0; i < names->len; i++)
	{
		if (audio_library_cancelled(cancel))
			break;
		gchar *path = g_build_filename(
			dir_path, g_ptr_array_index(names, i), NULL);
		GStatBuf st;

		if (g_lstat(path, &st) != 0)
			report->skipped++;
		else if (S_ISLNK(st.st_mode))
			report->skipped++;
		else if (S_ISDIR(st.st_mode))
			walk_dir(path, plugins, timeout_ms, cancel, report);
		else if (S_ISREG(st.st_mode))
		{
			AudioLibraryOutcome outcome;

			report->probed++;
			outcome = validate_file(path, plugins, timeout_ms,
						cancel);
			count_outcome(report, outcome);
		}
		else
			report->skipped++;
		g_free(path);
		if (audio_library_cancelled(cancel))
			break;
	}
	g_ptr_array_unref(names);
	return TRUE;
}

static gboolean set_env_value(const gchar *name, const gchar *value,
			      gchar **old)
{
	*old = g_strdup(g_getenv(name));
	return g_setenv(name, value, TRUE);
}

static void restore_env_value(const gchar *name, const gchar *old)
{
	if (old)
		g_setenv(name, old, TRUE);
	else
		g_unsetenv(name);
}

static void remove_tree(const gchar *path)
{
	GStatBuf st;

	if (g_lstat(path, &st) != 0)
		return;
	if (!S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode))
	{
		g_remove(path);
		return;
	}
	GDir *dir = g_dir_open(path, 0, NULL);
	if (dir)
	{
		const gchar *name;

		while ((name = g_dir_read_name(dir)))
		{
			gchar *child = g_build_filename(path, name, NULL);
			remove_tree(child);
			g_free(child);
		}
		g_dir_close(dir);
	}
	g_rmdir(path);
}

gboolean audio_library_scan(const char *root,
			    const AudioLibraryOptions *options,
			    AudioLibraryReport *report, GError **error)
{
	gchar *resolved = NULL;
	gchar *isolated = NULL;
	gchar *old_user = NULL, *old_config = NULL;
	gchar *old_cache = NULL, *old_data = NULL;
	GPtrArray *plugins = NULL;
	gboolean ok = FALSE;
	GStatBuf st;

	if (!report)
		return FALSE;
	xmms_usleep(0);
	memset(report, 0, sizeof *report);
	if (!root || !*root)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "an explicit root directory is required");
		return FALSE;
	}
	if (!options || options->n_plugin_dirs == 0)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "at least one input plugin directory is required");
		return FALSE;
	}
	resolved = realpath(root, NULL);
	if (!resolved || g_lstat(resolved, &st) != 0 || !S_ISDIR(st.st_mode))
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NOTDIR,
			    "root is not an existing directory");
		g_free(resolved);
		return FALSE;
	}
	isolated = g_dir_make_tmp("xmms-audio-library-XXXXXX", error);
	if (!isolated)
	{
		g_free(resolved);
		return FALSE;
	}
	set_env_value("XMMS_USER_DIR", isolated, &old_user);
	set_env_value("XDG_CONFIG_HOME", isolated, &old_config);
	set_env_value("XDG_CACHE_HOME", isolated, &old_cache);
	set_env_value("XDG_DATA_HOME", isolated, &old_data);
	plugins = g_ptr_array_new();
	if (load_plugins(options, plugins, error) && plugins->len > 0)
	{
		ok = walk_dir(resolved, plugins, options->timeout_ms,
			      options->cancel, report);
		if (!ok)
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_IO,
				    "cannot scan the root directory");
	}
	else if (plugins->len == 0)
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_NOENT,
			    "no input plugins found in the configured plugin directories");
	for (guint i = 0; i < plugins->len; i++)
	{
		LoadedPlugin *loaded = g_ptr_array_index(plugins, i);
		if (loaded->module)
			g_module_close(loaded->module);
		g_free(loaded->path);
		g_free(loaded);
	}
	g_ptr_array_unref(plugins);
	restore_env_value("XMMS_USER_DIR", old_user);
	restore_env_value("XDG_CONFIG_HOME", old_config);
	restore_env_value("XDG_CACHE_HOME", old_cache);
	restore_env_value("XDG_DATA_HOME", old_data);
	g_free(old_user);
	g_free(old_config);
	g_free(old_cache);
	g_free(old_data);
	remove_tree(isolated);
	g_free(isolated);
	g_free(resolved);
	return ok;
}
