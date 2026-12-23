#include "audio-library.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static AudioLibraryCancel *active_cancel;
static volatile sig_atomic_t caught_signal;

static void on_signal(int sig)
{
	caught_signal = sig;
	if (active_cancel)
		audio_library_request_cancel(active_cancel);
}

static gchar *default_plugin_dir(void)
{
	gchar *exe = g_file_read_link("/proc/self/exe", NULL);
	gchar *dir, *profile, *path;

	if (!exe)
		return g_strdup("plugins/Input");
	dir = g_path_get_dirname(exe);
	profile = g_path_get_dirname(dir);
	path = g_build_filename(profile, "plugins", "Input", NULL);
	g_free(profile);
	g_free(dir);
	g_free(exe);
	return path;
}

static void usage(FILE *out)
{
	fprintf(out, "usage: xmms-audio-library [--timeout-ms MS] "
		     "[--plugin-dir DIR]... ROOT\n");
	fprintf(out, "Scans ROOT read-only through built input plugins and a "
		     "discard sink.\n");
}

int main(int argc, char **argv)
{
	GPtrArray *dirs = g_ptr_array_new_with_free_func(g_free);
	const char *root = NULL;
	guint timeout_ms = 30000;
	AudioLibraryReport report;
	AudioLibraryOptions options;
	AudioLibraryCancel cancel = { 0 };
	GError *error = NULL;
	struct sigaction action;
	int exit_code = 0;

	for (int i = 1; i < argc; i++)
	{
		if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h"))
		{
			usage(stdout);
			g_ptr_array_unref(dirs);
			return 0;
		}
		if (!strcmp(argv[i], "--plugin-dir") && i + 1 < argc)
		{
			g_ptr_array_add(dirs, g_strdup(argv[++i]));
			continue;
		}
		if (!strcmp(argv[i], "--timeout-ms") && i + 1 < argc)
		{
			char *end = NULL;
			unsigned long parsed = strtoul(argv[++i], &end, 10);

			if (!end || *end || parsed == 0 || parsed > 3600000)
			{
				fprintf(stderr,
					"xmms-audio-library: invalid timeout: %s\n",
					argv[i]);
				g_ptr_array_unref(dirs);
				return 2;
			}
			timeout_ms = (guint) parsed;
			continue;
		}
		if (!strcmp(argv[i], "--"))
		{
			if (i + 1 < argc && !root)
				root = argv[++i];
			if (i + 1 < argc || !root)
			{
				usage(stderr);
				g_ptr_array_unref(dirs);
				return 2;
			}
			break;
		}
		if (argv[i][0] == '-' && argv[i][1])
		{
			fprintf(stderr, "xmms-audio-library: unknown option: %s\n",
				argv[i]);
			g_ptr_array_unref(dirs);
			return 2;
		}
		if (root)
		{
			usage(stderr);
			g_ptr_array_unref(dirs);
			return 2;
		}
		root = argv[i];
	}
	if (!root || !*root)
	{
		fprintf(stderr,
			"xmms-audio-library: an explicit root directory is required\n");
		usage(stderr);
		g_ptr_array_unref(dirs);
		return 2;
	}
	if (dirs->len == 0)
		g_ptr_array_add(dirs, default_plugin_dir());
	options = (AudioLibraryOptions){
		.plugin_dirs = (const char *const *) dirs->pdata,
		.n_plugin_dirs = dirs->len,
		.timeout_ms = timeout_ms,
		.cancel = &cancel,
	};
	active_cancel = &cancel;
	memset(&action, 0, sizeof action);
	action.sa_handler = on_signal;
	sigemptyset(&action.sa_mask);
	sigaction(SIGINT, &action, NULL);
	sigaction(SIGTERM, &action, NULL);
	if (!audio_library_scan(root, &options, &report, &error))
	{
		fprintf(stderr, "xmms-audio-library: %s\n", error->message);
		g_clear_error(&error);
		exit_code = 2;
	}
	else
	{
		printf("probed: %" G_GUINT64_FORMAT
		       " (regular files under root; excludes symlinks, special files and files not reached after cancellation)\n",
		       report.probed);
		printf("fully_decoded: %" G_GUINT64_FORMAT "\n",
		       report.fully_decoded);
		printf("unsupported: %" G_GUINT64_FORMAT "\n",
		       report.unsupported);
		printf("metadata_failures: %" G_GUINT64_FORMAT "\n",
		       report.metadata_failures);
		printf("decode_errors: %" G_GUINT64_FORMAT "\n",
		       report.decode_errors);
		printf("stalls: %" G_GUINT64_FORMAT "\n", report.stalls);
		printf("cancelled: %" G_GUINT64_FORMAT "\n", report.cancelled);
		printf("skipped: %" G_GUINT64_FORMAT
		       " (symlinks and non-regular entries)\n", report.skipped);
		printf("denominator: probed = fully_decoded + unsupported + "
		       "metadata_failures + decode_errors + stalls + cancelled\n");
		if (report.cancelled || caught_signal)
			exit_code = caught_signal ? 128 + caught_signal : 130;
	}
	active_cancel = NULL;
	g_ptr_array_unref(dirs);
	return exit_code;
}
