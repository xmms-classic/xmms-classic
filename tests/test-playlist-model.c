#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <glib.h>
#include <glib/gstdio.h>
#include <pthread.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"
Config cfg;

void playlist_notify_init(pthread_t main_thread) { (void) main_thread; }
void playlist_notify_list(void) {}
void playlist_notify_position(void) {}
void playlist_notify_check_position(int pos) { (void) pos; }
void playlist_notify_clear(void) {}
void playlist_notify_info_text(void) {}
void playlist_notify_song_info(int rate, int freq, int nch)
{
	(void) rate; (void) freq; (void) nch;
}
void playlist_notify_playback_start(void) {}
void playlist_notify_playback_started(const char *filename) { (void) filename; }
void playlist_notify_set_viewport(int first, int count)
{
	(void) first; (void) count;
}
void playlist_notify_get_viewport(int *first, int *count)
{
	*first = 0;
	*count = 0;
}
void playlist_request_info_scan(void) {}

GList *skinlist = NULL;

gboolean get_input_playing(void) { return FALSE; }
void input_play(char *filename) { (void) filename; }
void input_stop(void) {}
int input_get_time(void) { return -1; }
void scan_skins(void) {}
void load_skin(const gchar *path) { (void) path; }

static PlaylistEntry *add_entry(const char *filename, const char *title,
				int length)
{
	PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

	entry->filename = g_strdup(filename);
	entry->title = g_strdup(title);
	entry->length = length;
	playlist = g_list_append(playlist, entry);
	return entry;
}

static void clear_playlist(void)
{
	GList *node;

	for (node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;

		g_free(entry->filename);
		g_free(entry->title);
		g_free(entry);
	}
	g_list_free(playlist);
	playlist = NULL;
	g_list_free(shuffle_list);
	shuffle_list = NULL;
	g_list_free(queued_list);
	queued_list = NULL;
	playlist_set_current_locked(NULL);
}

static void reset_state(void)
{
	memset(&cfg, 0, sizeof cfg);
	clear_playlist();
}

static void fill_playlist(void)
{
	add_entry("/tmp/a.mp3", "Bravo", 125000);
	add_entry("/tmp/b.mp3", "alpha", -1);
	add_entry("/tmp/c.mp3", NULL, 65000);
}

static PlaylistEntry *entry_at(GList *node)
{
	g_assert_nonnull(node);
	return node->data;
}

static gchar *write_temp(const char *contents, const char *suffix)
{
	gchar *path = NULL;
	gchar *named;
	gint fd = g_file_open_tmp("xmms-playlist-XXXXXX", &path, NULL);

	g_assert_cmpint(fd, >=, 0);
	close(fd);
	if (contents)
	{
		gboolean written = g_file_set_contents(path, contents, -1, NULL);

		g_assert_true(written);
	}
	if (!suffix || !*suffix)
		return path;
	named = g_strconcat(path, suffix, NULL);
	g_assert_cmpint(g_rename(path, named), ==, 0);
	g_free(path);
	return named;
}

static void test_save_m3u(void)
{
	reset_state();
	gchar *path = write_temp(NULL, ".m3u");
	gchar *data = NULL;

	fill_playlist();
	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_save(path, FALSE));
	{
		gboolean read_ok = g_file_get_contents(path, &data, NULL, NULL);

		g_assert_true(read_ok);
	}
	g_assert_cmpstr(data, ==,
		"#EXTM3U\n"
		"#EXTINF:125,Bravo\n/tmp/a.mp3\n"
		"#EXTINF:-1,alpha\n/tmp/b.mp3\n"
		"/tmp/c.mp3\n");
	g_free(data);
	g_unlink(path);
	g_free(path);
	clear_playlist();
}

static void test_save_pls(void)
{
	reset_state();
	gchar *path = write_temp(NULL, ".pls");
	gchar *data = NULL;

	fill_playlist();
	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_save(path, TRUE));
	{
		gboolean read_ok = g_file_get_contents(path, &data, NULL, NULL);

		g_assert_true(read_ok);
	}
	g_assert_cmpstr(data, ==,
		"[playlist]\n"
		"NumberOfEntries=3\n"
		"File1=/tmp/a.mp3\n"
		"File2=/tmp/b.mp3\n"
		"File3=/tmp/c.mp3\n");
	g_free(data);
	g_unlink(path);
	g_free(path);
	clear_playlist();
}

static void test_load_m3u_round_trip(void)
{
	reset_state();
	gchar *path = write_temp(NULL, ".m3u");
	GList *node;

	fill_playlist();
	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_save(path, FALSE));
	clear_playlist();
	g_assert_true(playlist_load(path));

	g_assert_cmpint(g_list_length(playlist), ==, 3);
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/a.mp3");
	g_assert_cmpstr(entry_at(node)->title, ==, "Bravo");
	g_assert_cmpint(entry_at(node)->length, ==, 125000);
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "alpha");
	g_assert_cmpint(entry_at(node)->length, ==, -1);
	node = g_list_next(node);
	g_assert_null(entry_at(node)->title);
	g_assert_cmpint(entry_at(node)->length, ==, -1);

	g_unlink(path);
	g_free(path);
	clear_playlist();
}

static void test_load_pls_metadata(void)
{
	reset_state();
	gchar *path = write_temp(
		"[playlist]\n"
		"NumberOfEntries=2\n"
		"File1=/tmp/x.mp3\n"
		"Title1=X title\n"
		"File2=/tmp/y.mp3\n"
		"Title2=Y title\n", ".pls");
	GList *node;

	cfg.use_pl_metadata = TRUE;
	g_assert_true(playlist_load(path));
	g_assert_cmpint(g_list_length(playlist), ==, 2);
	node = playlist;
	g_assert_cmpstr(entry_at(node)->title, ==, "X title");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "Y title");
	clear_playlist();

	cfg.use_pl_metadata = FALSE;
	g_assert_true(playlist_load(path));
	g_assert_null(entry_at(playlist)->title);
	clear_playlist();

	g_unlink(path);
	g_free(path);
}

static void test_sort_by_title(void)
{
	reset_state();
	GList *node;

	add_entry("/tmp/3.mp3", "charlie", -1);
	add_entry("/tmp/1.mp3", "Alpha", -1);
	add_entry("/tmp/2.mp3", "bravo", -1);

	playlist_sort_by_title();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->title, ==, "Alpha");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "bravo");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "charlie");
	clear_playlist();
}

static void test_sort_by_filename_and_reverse(void)
{
	reset_state();
	GList *node;

	add_entry("/tmp/third.mp3", "c", -1);
	add_entry("/tmp/first.mp3", "a", -1);
	add_entry("/tmp/second.mp3", "b", -1);

	playlist_sort_by_filename();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/first.mp3");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/second.mp3");

	playlist_reverse();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/tmp/third.mp3");
	clear_playlist();
}

static void test_selection_range_and_invert(void)
{
	reset_state();
	GList *selected;

	add_entry("/tmp/a.mp3", "a", -1);
	add_entry("/tmp/b.mp3", "b", -1);
	add_entry("/tmp/c.mp3", "c", -1);

	playlist_select_all(TRUE);
	g_assert_cmpint(playlist_get_num_selected(), ==, 3);
	playlist_select_invert_all();
	g_assert_cmpint(playlist_get_num_selected(), ==, 0);

	playlist_select_range(1, 2, TRUE);
	selected = playlist_get_selected();
	g_assert_cmpint(g_list_length(selected), ==, 2);
	g_assert_cmpint(GPOINTER_TO_INT(selected->data), ==, 1);
	g_assert_cmpint(GPOINTER_TO_INT(g_list_next(selected)->data), ==, 2);
	g_list_free(selected);
	g_assert_cmpint(playlist_get_num_selected(), ==, 2);
	clear_playlist();
}

static void test_queue_helpers(void)
{
	reset_state();
	add_entry("/tmp/a.mp3", "a", -1);
	add_entry("/tmp/b.mp3", "b", -1);

	g_assert_cmpint(get_playlist_queue_length(), ==, 0);
	playlist_queue_position(1);
	g_assert_cmpint(get_playlist_queue_length(), ==, 1);
	g_assert_true(playlist_is_position_queued(1));
	g_assert_false(playlist_is_position_queued(0));
	g_assert_cmpint(playlist_get_playqueue_position_from_playlist_position(1), ==, 0);
	g_assert_cmpint(playlist_get_playlist_position_from_playqueue_position(0), ==, 1);
	playlist_queue_remove(1);
	g_assert_cmpint(get_playlist_queue_length(), ==, 0);
	clear_playlist();
}

static gchar *write_dated_file(time_t mtime)
{
	gchar *path = NULL;
	struct utimbuf times = {mtime, mtime};
	gint fd = g_file_open_tmp("xmms-playlist-date-XXXXXX", &path, NULL);
	gint rc;

	g_assert_cmpint(fd, >=, 0);
	close(fd);
	rc = utime(path, &times);
	g_assert_cmpint(rc, ==, 0);
	return path;
}

static void test_sort_by_path(void)
{
	GList *node;

	reset_state();
	add_entry("/alpha/z.mp3", "z", -1);
	add_entry("/beta/a.mp3", "a", -1);

	playlist_sort_by_path();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, "/alpha/z.mp3");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->filename, ==, "/beta/a.mp3");
	clear_playlist();
}

static void test_sort_by_date(void)
{
	gchar *newest = write_dated_file(3000);
	gchar *oldest = write_dated_file(1000);
	gchar *middle = write_dated_file(2000);
	GList *node;

	reset_state();
	add_entry(newest, "newest", -1);
	add_entry(oldest, "oldest", -1);
	add_entry(middle, "middle", -1);

	playlist_sort_by_date();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->filename, ==, oldest);
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->filename, ==, middle);
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->filename, ==, newest);

	clear_playlist();
	g_unlink(newest);
	g_unlink(oldest);
	g_unlink(middle);
	g_free(newest);
	g_free(oldest);
	g_free(middle);
}

static void test_sort_selected(void)
{
	PlaylistEntry *first;
	PlaylistEntry *second;
	GList *node;

	reset_state();
	first = add_entry("/tmp/c.mp3", "charlie", -1);
	add_entry("/tmp/a.mp3", "alpha", -1);
	second = add_entry("/tmp/b.mp3", "bravo", -1);
	add_entry("/tmp/d.mp3", "delta", -1);
	first->selected = TRUE;
	second->selected = TRUE;

	playlist_sort_selected_by_title();
	node = playlist;
	g_assert_cmpstr(entry_at(node)->title, ==, "bravo");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "alpha");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "charlie");
	node = g_list_next(node);
	g_assert_cmpstr(entry_at(node)->title, ==, "delta");
	clear_playlist();
}

static void test_randomize_shape(void)
{
	PlaylistEntry *entries[5];
	int i;

	reset_state();
	for (i = 0; i < 5; i++)
	{
		gchar *filename = g_strdup_printf("/tmp/%d.mp3", i);
		entries[i] = add_entry(filename, "title", -1);
		g_free(filename);
	}

	playlist_random();
	g_assert_cmpint(g_list_length(playlist), ==, 5);
	for (i = 0; i < 5; i++)
	{
		GList *node = g_list_find(playlist, entries[i]);

		g_assert_nonnull(node);
	}

	for (i = 0; i < 5; i += 2)
		entries[i]->selected = TRUE;
	playlist_randomize_selected();
	g_assert_cmpint(g_list_length(playlist), ==, 5);
	for (i = 0; i < 5; i++)
	{
		GList *node = g_list_find(playlist, entries[i]);

		g_assert_nonnull(node);
	}
	g_assert_cmpint(playlist_get_num_selected(), ==, 3);
	clear_playlist();
}

typedef struct
{
	gint stop;
} SaveWorker;

static void *mutation_worker(void *data)
{
	SaveWorker *worker = data;

	while (!g_atomic_int_get(&worker->stop))
	{
		__playlist_ins("/tmp/thread.mp3", 0);
		playlist_delete_index(0);
	}
	return NULL;
}

static void test_save_concurrent_mutation(void)
{
	gchar *path = write_temp(NULL, ".m3u");
	SaveWorker worker = {0};
	pthread_t thread;
	struct timespec deadline;
	int rc;
	int i;

	reset_state();
	fill_playlist();
	rc = pthread_create(&thread, NULL, mutation_worker, &worker);
	g_assert_cmpint(rc, ==, 0);
	for (i = 0; i < 200; i++)
		g_assert_true(playlist_save(path, FALSE));
	g_atomic_int_set(&worker.stop, 1);
	clock_gettime(CLOCK_REALTIME, &deadline);
	deadline.tv_sec += 10;
	if (pthread_timedjoin_np(thread, NULL, &deadline) != 0)
		g_error("playlist_save deadlocked with a concurrent mutation");

	g_unlink(path);
	g_free(path);
	clear_playlist();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/playlist-model/save-m3u", test_save_m3u);
	g_test_add_func("/playlist-model/save-pls", test_save_pls);
	g_test_add_func("/playlist-model/load-m3u-round-trip",
			test_load_m3u_round_trip);
	g_test_add_func("/playlist-model/load-pls-metadata",
			test_load_pls_metadata);
	g_test_add_func("/playlist-model/sort-by-title", test_sort_by_title);
	g_test_add_func("/playlist-model/sort-by-filename-and-reverse",
			test_sort_by_filename_and_reverse);
	g_test_add_func("/playlist-model/selection-range-and-invert",
			test_selection_range_and_invert);
	g_test_add_func("/playlist-model/queue-helpers", test_queue_helpers);
	g_test_add_func("/playlist-model/sort-by-path", test_sort_by_path);
	g_test_add_func("/playlist-model/sort-by-date", test_sort_by_date);
	g_test_add_func("/playlist-model/sort-selected", test_sort_selected);
	g_test_add_func("/playlist-model/randomize-shape", test_randomize_shape);
	g_test_add_func("/playlist-model/save-concurrent-mutation",
			test_save_concurrent_mutation);
	return g_test_run();
}
