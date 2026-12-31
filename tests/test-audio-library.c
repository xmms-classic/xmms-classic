#include "tools/audio-library.h"

#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef AUDIO_LIBRARY_HAVE_FFAUDIO
#define AUDIO_LIBRARY_HAVE_FFAUDIO 0
#endif

static gint string_compare(gconstpointer a, gconstpointer b)
{
	return g_strcmp0(*(const char *const *) a, *(const char *const *) b);
}

static const char *fixture_dir = AUDIO_LIBRARY_FIXTURE_DIR;
static const char *real_dir = AUDIO_LIBRARY_REAL_PLUGIN_DIR;

static guint8 wav_fixture[44 + 16000] =
	"RIFF\xa4\x3e\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0"
	"\x40\x1f\0\0\x80\x3e\0\0\x02\0\x10\0data\x80\x3e\0\0";

static void ensure_parent(const char *path)
{
	g_autofree gchar *dir = g_path_get_dirname(path);
	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
}

static void write_bytes(const char *path, const void *data, gsize size)
{
	GError *error = NULL;
	gboolean ok;

	ensure_parent(path);
	ok = g_file_set_contents(path, data, size, &error);
	g_assert_no_error(error);
	g_assert_true(ok);
}

static void write_text(const char *path, const char *text)
{
	write_bytes(path, text, strlen(text));
}

static void make_wav(const char *path)
{
	wav_fixture[44] = 0;
	write_bytes(path, wav_fixture, sizeof wav_fixture);
}

static void remove_tree(const char *path)
{
	GStatBuf st;

	if (g_lstat(path, &st) != 0)
		return;
	if (S_ISLNK(st.st_mode) || !S_ISDIR(st.st_mode))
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
			g_autofree gchar *child = g_build_filename(path, name, NULL);
			remove_tree(child);
		}
		g_dir_close(dir);
	}
	g_rmdir(path);
}

static void snapshot_dir(const char *dir_path, GPtrArray *entries)
{
	GDir *dir = g_dir_open(dir_path, 0, NULL);
	const gchar *name;

	g_assert_nonnull(dir);
	while ((name = g_dir_read_name(dir)))
	{
		g_autofree gchar *path = g_build_filename(dir_path, name, NULL);
		GStatBuf st;

		g_assert_cmpint(g_lstat(path, &st), ==, 0);
		if (S_ISLNK(st.st_mode))
		{
			g_autofree gchar *target = g_file_read_link(path, NULL);
			g_ptr_array_add(entries, g_strdup_printf("l:%s:%s", path,
								 target));
		}
		else if (S_ISDIR(st.st_mode))
		{
			g_ptr_array_add(entries, g_strdup_printf("d:%s", path));
			snapshot_dir(path, entries);
		}
		else if (S_ISREG(st.st_mode))
		{
			g_autofree gchar *data = NULL;
			gsize size = 0;
			g_autofree gchar *hash = NULL;
			GChecksum *sum = g_checksum_new(G_CHECKSUM_SHA256);

			gboolean ok = g_file_get_contents(path, &data, &size,
							  NULL);
			g_assert_true(ok);
			g_checksum_update(sum, (const guchar *) data, size);
			hash = g_strdup(g_checksum_get_string(sum));
			g_checksum_free(sum);
			g_ptr_array_add(entries, g_strdup_printf(
				"f:%s:%lld:%s", path,
				(long long) st.st_mtime, hash));
		}
	}
	g_dir_close(dir);
}

static void assert_snapshot_unchanged(const char *dir_path,
				      GPtrArray *before)
{
	GPtrArray *after = g_ptr_array_new_with_free_func(g_free);

	snapshot_dir(dir_path, after);
	g_ptr_array_sort(before, string_compare);
	g_ptr_array_sort(after, string_compare);
	g_assert_cmpuint(before->len, ==, after->len);
	for (guint i = 0; i < before->len; i++)
		g_assert_cmpstr(g_ptr_array_index(before, i), ==,
				g_ptr_array_index(after, i));
	g_ptr_array_unref(after);
}

static AudioLibraryOptions make_options(const char **dirs, guint n_dirs,
					guint timeout_ms,
					AudioLibraryCancel *cancel)
{
	return (AudioLibraryOptions){
		.plugin_dirs = dirs,
		.n_plugin_dirs = n_dirs,
		.timeout_ms = timeout_ms,
		.cancel = cancel,
	};
}

static void test_requires_root(void)
{
	GError *error = NULL;
	g_autofree gchar *base = g_dir_make_tmp("xmms-library-root-XXXXXX",
						NULL);
	g_autofree gchar *missing = g_build_filename(base, "missing", NULL);
	g_autofree gchar *file = g_build_filename(base, "file", NULL);
	const char *dirs[] = { fixture_dir };
	AudioLibraryOptions options = make_options(dirs, 1, 100, NULL);
	AudioLibraryReport report;
	g_autofree gchar *out = NULL;
	g_autofree gchar *err = NULL;
	int status = 0;

	g_assert_false(audio_library_scan(NULL, &options, &report, &error));
	g_assert_nonnull(error);
	g_clear_error(&error);
	g_assert_false(audio_library_scan("", &options, &report, &error));
	g_assert_nonnull(error);
	g_clear_error(&error);
	g_assert_false(audio_library_scan(missing, &options, &report, &error));
	g_assert_nonnull(error);
	g_clear_error(&error);
	write_text(file, "x");
	g_assert_false(audio_library_scan(file, &options, &report, &error));
	g_assert_nonnull(error);
	g_clear_error(&error);

	char *argv[] = { (char *) AUDIO_LIBRARY_BINARY, NULL };
	gboolean spawned = g_spawn_sync(NULL, argv, NULL, 0, NULL, NULL,
					&out, &err, &status, &error);
	g_assert_no_error(error);
	g_assert_true(spawned);
	gboolean exited = WIFEXITED(status);
	int code = WEXITSTATUS(status);

	g_assert_true(exited);
	g_assert_cmpint(code, !=, 0);
	g_assert_nonnull(strstr(err ? err : "", "explicit root"));
	remove_tree(base);
}

static void check_scan_fixture(void)
{
	g_autofree gchar *base = g_dir_make_tmp("xmms-library-scan-XXXXXX",
						NULL);
	g_autofree gchar *root = g_build_filename(base, "Music Library", NULL);
	g_autofree gchar *sentinel = g_build_filename(base, "user", NULL);
	g_autofree gchar *config = g_build_filename(sentinel, "config", NULL);
	g_autofree gchar *playlist = g_build_filename(sentinel,
						      "xmms.m3u", NULL);
	g_autofree gchar *outside = g_build_filename(base, "outside", NULL);
	g_autofree gchar *outside_song = g_build_filename(outside,
							  "outside.wav", NULL);
	g_autofree gchar *link_file = g_build_filename(root, "linked.wav",
						       NULL);
	g_autofree gchar *link_dir = g_build_filename(root, "linked-dir", NULL);
	const char *dirs[] = { fixture_dir, real_dir };
	AudioLibraryOptions options = make_options(dirs, 2, 200, NULL);
	AudioLibraryReport report;
	GError *error = NULL;
	g_autofree gchar *wav_path = g_build_filename(
		root, "Album One", "My Song.wav", NULL);
	GPtrArray *root_before = g_ptr_array_new_with_free_func(g_free);
	GPtrArray *user_before = g_ptr_array_new_with_free_func(g_free);
	const char *old_user = g_getenv("XMMS_USER_DIR");
	g_autofree gchar *saved_user = old_user ? g_strdup(old_user) : NULL;

	write_text(config, "sentinel config\n");
	write_text(playlist, "sentinel playlist\n");
	g_setenv("XMMS_USER_DIR", sentinel, TRUE);
	g_autofree gchar *stall_path = g_build_filename(root,
							"00 stall.dat", NULL);
	g_autofree gchar *ok_path = g_build_filename(root,
						     "fixture ok.dat", NULL);
	g_autofree gchar *meta_path = g_build_filename(root,
						       "fixture meta.dat", NULL);
	g_autofree gchar *decode_path = g_build_filename(root,
							 "fixture decode.dat", NULL);
	g_autofree gchar *notes_path = g_build_filename(root,
							"notes with spaces.txt", NULL);

	write_text(stall_path, "fixture-stall");
	write_text(ok_path, "fixture-ok");
	write_text(meta_path, "fixture-meta");
	write_text(decode_path, "fixture-decode");
	write_text(notes_path, "not audio");
	make_wav(wav_path);
	make_wav(outside_song);
	gint linked = symlink(outside_song, link_file);
	g_assert_cmpint(linked, ==, 0);
	linked = symlink(outside, link_dir);
	g_assert_cmpint(linked, ==, 0);
	snapshot_dir(root, root_before);
	snapshot_dir(sentinel, user_before);

	g_assert_true(audio_library_scan(root, &options, &report, &error));
	g_assert_no_error(error);
	g_assert_cmpuint(report.probed, ==, 6);
	g_assert_cmpuint(report.fully_decoded, ==,
			 1 + AUDIO_LIBRARY_HAVE_FFAUDIO);
	g_assert_cmpuint(report.unsupported, ==,
			 2 - AUDIO_LIBRARY_HAVE_FFAUDIO);
	g_assert_cmpuint(report.metadata_failures, ==, 1);
	g_assert_cmpuint(report.decode_errors, ==, 1);
	g_assert_cmpuint(report.stalls, ==, 1);
	g_assert_cmpuint(report.cancelled, ==, 0);
	g_assert_cmpuint(report.skipped, ==, 2);
	g_assert_cmpuint(report.probed, ==,
			 report.fully_decoded + report.unsupported +
			 report.metadata_failures + report.decode_errors +
			 report.stalls + report.cancelled);
	assert_snapshot_unchanged(root, root_before);
	assert_snapshot_unchanged(sentinel, user_before);
	const gchar *current_user = g_getenv("XMMS_USER_DIR");
	g_assert_cmpstr(current_user, ==, sentinel);
	if (saved_user)
		g_setenv("XMMS_USER_DIR", saved_user, TRUE);
	else
		g_unsetenv("XMMS_USER_DIR");
	g_ptr_array_unref(root_before);
	g_ptr_array_unref(user_before);
	remove_tree(base);
}

static void test_scan(void)
{
	check_scan_fixture();
	g_autofree gchar *base = g_dir_make_tmp("xmms-library-cli-XXXXXX",
						NULL);
	g_autofree gchar *root = g_build_filename(base, "CLI Library", NULL);
	g_autofree gchar *ok = g_build_filename(root,
						"Song with spaces.dat", NULL);
	g_autofree gchar *bad = g_build_filename(root, "bad file.txt", NULL);
	g_autofree gchar *out = NULL;
	g_autofree gchar *err = NULL;
	int status = 0;
	GError *error = NULL;

	write_text(ok, "fixture-ok");
	write_text(bad, "not audio");
	char *argv[] = {
		(char *) AUDIO_LIBRARY_BINARY, "--plugin-dir", (char *) fixture_dir,
		"--plugin-dir", (char *) real_dir, "--timeout-ms", "2000",
		(char *) root, NULL,
	};
	gboolean spawned = g_spawn_sync(NULL, argv, NULL, 0, NULL, NULL,
					&out, &err, &status, &error);
	g_assert_no_error(error);
	g_assert_true(spawned);
	gboolean exited = WIFEXITED(status);
	int code = WEXITSTATUS(status);

	g_assert_true(exited);
	g_assert_cmpint(code, ==, 0);
	g_assert_nonnull(strstr(out, "probed: 2"));
	g_assert_nonnull(strstr(out, "fully_decoded: 1"));
	g_assert_nonnull(strstr(out, "unsupported: 1"));
	g_assert_nonnull(strstr(out, "denominator:"));
	g_assert_null(strstr(out, "Song with spaces"));
	g_assert_null(strstr(out, root));
	remove_tree(base);
}

static gpointer cancel_later(gpointer data)
{
	g_usleep(400 * 1000);
	audio_library_request_cancel(data);
	return NULL;
}

static void test_cancellation(void)
{
	g_autofree gchar *base = g_dir_make_tmp("xmms-library-cancel-XXXXXX",
						NULL);
	g_autofree gchar *stall = g_build_filename(base, "stall.dat", NULL);
	const char *dirs[] = { fixture_dir };
	AudioLibraryCancel cancel = { 0 };
	AudioLibraryOptions options = make_options(dirs, 1, 5000, &cancel);
	AudioLibraryReport report;
	GError *error = NULL;
	gint64 start;

	write_text(stall, "fixture-stall");
	GThread *thread = g_thread_new("cancel", cancel_later, &cancel);
	start = g_get_monotonic_time();
	g_assert_true(audio_library_scan(base, &options, &report, &error));
	g_assert_no_error(error);
	g_thread_join(thread);
	g_assert_cmpuint(report.probed, ==, 1);
	g_assert_cmpuint(report.cancelled, ==, 1);
	g_assert_cmpuint(report.stalls, ==, 0);
	gint64 elapsed = g_get_monotonic_time() - start;
	g_assert_cmpint(elapsed, <, 3 * G_TIME_SPAN_SECOND);
	remove_tree(base);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/audio-library/requires-root", test_requires_root);
	g_test_add_func("/audio-library/scan", test_scan);
	g_test_add_func("/audio-library/cancellation", test_cancellation);
	return g_test_run();
}
