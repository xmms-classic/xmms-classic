#include <glib.h>
#include <glib/gstdio.h>

#include "Output/disk_writer/disk_writer_naming.h"

static gchar *build_path(const gchar *filename, const gchar *title, gint pos,
			 gboolean use_suffix)
{
	return disk_writer_naming_build_path("/out", filename, title, pos,
					     use_suffix);
}

static void test_suffix_keeps_last_extension(void)
{
	gchar *path = build_path("track.flac", "Ignored", 3, TRUE);

	g_assert_cmpstr(path, ==, "/out/track.flac.wav");
	g_free(path);
}

static void test_no_suffix_strips_last_extension(void)
{
	gchar *path = build_path("track.flac", "Ignored", 3, FALSE);

	g_assert_cmpstr(path, ==, "/out/track.wav");
	g_free(path);
}

static void test_filename_uses_only_its_basename(void)
{
	gchar *path = build_path("/music/album/track.mp3", NULL, 0, FALSE);

	g_assert_cmpstr(path, ==, "/out/track.wav");
	g_free(path);
}

static void test_empty_filename_uses_title_with_slashes_replaced(void)
{
	gchar *path = build_path("", "Artist / Song", 4, FALSE);

	g_assert_cmpstr(path, ==, "/out/Artist - Song.wav");
	g_free(path);
}

static void test_absent_filename_uses_title(void)
{
	gchar *path = build_path(NULL, "Some Title", 2, TRUE);

	g_assert_cmpstr(path, ==, "/out/Some Title.wav");
	g_free(path);
}

static void test_empty_title_falls_back_to_position(void)
{
	gchar *path = build_path(NULL, "", 7, FALSE);

	g_assert_cmpstr(path, ==, "/out/xmms-7.wav");
	g_free(path);
}

static void test_absent_title_falls_back_to_position(void)
{
	gchar *path = build_path(NULL, NULL, 0, TRUE);

	g_assert_cmpstr(path, ==, "/out/xmms-0.wav");
	g_free(path);
}

static void test_extension_only_filename_needs_title(void)
{
	gchar *path = build_path(".mp3", "Fallback Title", 1, FALSE);

	g_assert_cmpstr(path, ==, "/out/Fallback Title.wav");
	g_free(path);
}

static void test_normal_filename_does_not_need_title(void)
{
	g_assert_false(disk_writer_naming_needs_title("track.mp3", TRUE));
	g_assert_false(disk_writer_naming_needs_title("track.mp3", FALSE));
	g_assert_false(disk_writer_naming_needs_title("/music/track", FALSE));
}

static void test_empty_or_absent_filename_needs_title(void)
{
	g_assert_true(disk_writer_naming_needs_title(NULL, TRUE));
	g_assert_true(disk_writer_naming_needs_title(NULL, FALSE));
	g_assert_true(disk_writer_naming_needs_title("", TRUE));
	g_assert_true(disk_writer_naming_needs_title("", FALSE));
	g_assert_true(disk_writer_naming_needs_title(".mp3", FALSE));
}

static void test_indexed_paths(void)
{
	gchar *path = disk_writer_naming_indexed_path("/out/track.wav", 0);

	g_assert_cmpstr(path, ==, "/out/track.wav");
	g_free(path);
	path = disk_writer_naming_indexed_path("/out/track.wav", 1);
	g_assert_cmpstr(path, ==, "/out/track-1.wav");
	g_free(path);
	path = disk_writer_naming_indexed_path("/out/track.wav", 2);
	g_assert_cmpstr(path, ==, "/out/track-2.wav");
	g_free(path);
}

static void assert_file_contents(const gchar *path, const gchar *expected)
{
	g_autofree gchar *contents = NULL;
	gboolean ok = g_file_get_contents(path, &contents, NULL, NULL);

	g_assert_true(ok);
	g_assert_cmpstr(contents, ==, expected);
}

static void test_exclusive_collision(void)
{
	g_autofree gchar *dir = g_dir_make_tmp("xmms-disk-writer.XXXXXX",
					       NULL);
	g_autofree gchar *first = g_build_filename(dir, "track.wav", NULL);
	g_autofree gchar *second = disk_writer_naming_indexed_path(first, 1);
	g_autofree gchar *third = disk_writer_naming_indexed_path(first, 2);
	g_autofree gchar *opened = NULL;
	gboolean written_first = g_file_set_contents(first, "keep", -1, NULL);
	gboolean written_second = g_file_set_contents(second, "older", -1,
						      NULL);
	FILE *file;
	int write_result, close_result, unlink_result, rmdir_result;

	g_assert_nonnull(dir);
	g_assert_true(written_first);
	g_assert_true(written_second);
	file = disk_writer_naming_open_exclusive(first, &opened);
	g_assert_nonnull(file);
	g_assert_cmpstr(opened, ==, third);
	write_result = fputs("new", file);
	g_assert_cmpint(write_result, >=, 0);
	close_result = fclose(file);
	g_assert_cmpint(close_result, ==, 0);
	assert_file_contents(first, "keep");
	assert_file_contents(second, "older");
	assert_file_contents(third, "new");
	unlink_result = g_unlink(first);
	g_assert_cmpint(unlink_result, ==, 0);
	unlink_result = g_unlink(second);
	g_assert_cmpint(unlink_result, ==, 0);
	unlink_result = g_unlink(third);
	g_assert_cmpint(unlink_result, ==, 0);
	rmdir_result = g_rmdir(dir);
	g_assert_cmpint(rmdir_result, ==, 0);
}

typedef struct
{
	GMutex mutex;
	GCond cond;
	guint ready;
	gboolean go;
	const gchar *path;
} RaceState;

typedef struct
{
	RaceState *state;
	const gchar *payload;
	gchar *opened;
	gboolean ok;
} RaceJob;

static gpointer race_open(gpointer data)
{
	RaceJob *job = data;
	RaceState *state = job->state;
	FILE *file;

	g_mutex_lock(&state->mutex);
	state->ready++;
	g_cond_broadcast(&state->cond);
	while (!state->go)
		g_cond_wait(&state->cond, &state->mutex);
	g_mutex_unlock(&state->mutex);
	file = disk_writer_naming_open_exclusive(state->path, &job->opened);
	job->ok = file != NULL;
	if (file)
	{
		int write_result = fputs(job->payload, file);
		int close_result = fclose(file);

		g_assert_cmpint(write_result, >=, 0);
		g_assert_cmpint(close_result, ==, 0);
	}
	return NULL;
}

static void test_exclusive_race(void)
{
	g_autofree gchar *dir = g_dir_make_tmp("xmms-disk-writer.XXXXXX",
					       NULL);
	g_autofree gchar *first = g_build_filename(dir, "track.wav", NULL);
	g_autofree gchar *second = disk_writer_naming_indexed_path(first, 1);
	RaceState state = { 0 };
	RaceJob jobs[2] = {
		{ .payload = "alpha" },
		{ .payload = "beta" },
	};
	GThread *threads[2];
	g_autofree gchar *contents0 = NULL;
	g_autofree gchar *contents1 = NULL;
	gboolean read0, read1;
	int unlink_result, rmdir_result;

	g_assert_nonnull(dir);
	g_mutex_init(&state.mutex);
	g_cond_init(&state.cond);
	state.path = first;
	for (guint i = 0; i < G_N_ELEMENTS(jobs); i++)
	{
		jobs[i].state = &state;
		threads[i] = g_thread_new("disk-open", race_open, &jobs[i]);
	}
	g_mutex_lock(&state.mutex);
	while (state.ready < G_N_ELEMENTS(jobs))
		g_cond_wait(&state.cond, &state.mutex);
	state.go = TRUE;
	g_cond_broadcast(&state.cond);
	g_mutex_unlock(&state.mutex);
	for (guint i = 0; i < G_N_ELEMENTS(jobs); i++)
		g_thread_join(threads[i]);
	g_assert_true(jobs[0].ok);
	g_assert_true(jobs[1].ok);
	g_assert_cmpstr(jobs[0].opened, !=, jobs[1].opened);
	g_assert_true(g_strcmp0(jobs[0].opened, first) == 0 ||
		      g_strcmp0(jobs[0].opened, second) == 0);
	g_assert_true(g_strcmp0(jobs[1].opened, first) == 0 ||
		      g_strcmp0(jobs[1].opened, second) == 0);
	read0 = g_file_get_contents(jobs[0].opened, &contents0, NULL, NULL);
	read1 = g_file_get_contents(jobs[1].opened, &contents1, NULL, NULL);
	g_assert_true(read0);
	g_assert_true(read1);
	g_assert_true((g_strcmp0(contents0, "alpha") == 0 &&
		       g_strcmp0(contents1, "beta") == 0) ||
		      (g_strcmp0(contents0, "beta") == 0 &&
		       g_strcmp0(contents1, "alpha") == 0));
	unlink_result = g_unlink(jobs[0].opened);
	g_assert_cmpint(unlink_result, ==, 0);
	unlink_result = g_unlink(jobs[1].opened);
	g_assert_cmpint(unlink_result, ==, 0);
	rmdir_result = g_rmdir(dir);
	g_assert_cmpint(rmdir_result, ==, 0);
	g_free(jobs[0].opened);
	g_free(jobs[1].opened);
	g_cond_clear(&state.cond);
	g_mutex_clear(&state.mutex);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/disk-writer/naming-suffix",
			test_suffix_keeps_last_extension);
	g_test_add_func("/disk-writer/naming-no-suffix",
			test_no_suffix_strips_last_extension);
	g_test_add_func("/disk-writer/naming-basename",
			test_filename_uses_only_its_basename);
	g_test_add_func("/disk-writer/naming-title-slash",
			test_empty_filename_uses_title_with_slashes_replaced);
	g_test_add_func("/disk-writer/naming-title",
			test_absent_filename_uses_title);
	g_test_add_func("/disk-writer/naming-empty-title",
			test_empty_title_falls_back_to_position);
	g_test_add_func("/disk-writer/naming-absent-title",
			test_absent_title_falls_back_to_position);
	g_test_add_func("/disk-writer/naming-extension-only",
			test_extension_only_filename_needs_title);
	g_test_add_func("/disk-writer/needs-title-normal",
			test_normal_filename_does_not_need_title);
	g_test_add_func("/disk-writer/needs-title-empty",
			test_empty_or_absent_filename_needs_title);
	g_test_add_func("/disk-writer/indexed-paths", test_indexed_paths);
	g_test_add_func("/disk-writer/exclusive-collision",
			test_exclusive_collision);
	g_test_add_func("/disk-writer/exclusive-race",
			test_exclusive_race);
	return g_test_run();
}
