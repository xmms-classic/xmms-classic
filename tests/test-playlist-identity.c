#include <glib.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"

Config cfg;

/*
 * The notify layer is faked with a small state machine so a track change
 * can be placed at the exact point where the old check-then-read structure
 * had its window: right after the identity decision.  Whatever structure
 * playlist_set_info_identity uses, the dispatch must carry the token that
 * was current when the identity was accepted, never a token read after the
 * change.
 */
static PlaybackIdentity fake_identity = { 1, 1 };
static PlaylistNotifyToken fake_token = { 1, 1 };
static gboolean change_after_identity_check;
static PlaylistNotifyToken dispatched_token;
static guint dispatch_count;

static void fake_track_change(void)
{
	fake_identity = (PlaybackIdentity) { 2, 2 };
	fake_token = (PlaylistNotifyToken) { 2, 2 };
}

void playlist_notify_init(pthread_t main_thread) { (void) main_thread; }
void playlist_notify_info_text_set(const gchar *text) { (void) text; }
void playlist_notify_song_info_for(PlaylistNotifyToken token, int rate,
				   int freq, int nch)
{
	(void) rate; (void) freq; (void) nch;
	dispatched_token = token;
	dispatch_count++;
}
PlaylistNotifyToken playlist_notify_callback_token(void)
{
	return fake_token;
}
gboolean playlist_notify_token_current(PlaylistNotifyToken token)
{
	return token.playback_id == fake_token.playback_id &&
		token.state_token == fake_token.state_token;
}
PlaybackIdentity playlist_notify_playback_identity(void)
{
	return fake_identity;
}
gboolean playlist_notify_identity_current(PlaybackIdentity identity)
{
	gboolean current = identity.playback_id == fake_identity.playback_id &&
		identity.epoch == fake_identity.epoch;

	if (current && change_after_identity_check)
		fake_track_change();
	return current;
}
gboolean playlist_notify_identity_token_current(PlaybackIdentity identity,
						PlaylistNotifyToken *token)
{
	gboolean current = identity.playback_id == fake_identity.playback_id &&
		identity.epoch == fake_identity.epoch;

	if (!current)
		return FALSE;
	*token = fake_token;
	if (change_after_identity_check)
		fake_track_change();
	return TRUE;
}
guint64 playlist_notify_playback_id(void) { return 0; }
void playlist_notify_playback_position(gint time_ms) { (void) time_ms; }
void playlist_notify_playback_seek(void) {}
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
void playlist_notify_playback_stopped(void) {}
void playlist_notify_playback_ended(void) {}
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

static PlaylistEntry *add_entry(const char *filename, const char *title)
{
	PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

	entry->filename = g_strdup(filename);
	entry->title = g_strdup(title);
	entry->length = -1;
	playlist = g_list_append(playlist, entry);
	return entry;
}

static void add_many_entries(gint count)
{
	GList *new_entries = NULL;
	gint i;

	for (i = 0; i < count; i++)
	{
		PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

		entry->filename = g_strdup_printf("/tmp/entry-%05d.mp3", i);
		entry->title = g_strdup_printf("Track %05d", i);
		entry->length = -1;
		new_entries = g_list_prepend(new_entries, entry);
	}
	new_entries = g_list_reverse(new_entries);
	playlist = g_list_concat(playlist, new_entries);
}

static void test_stable_entry_identity(void)
{
	GPtrArray *rows;
	PlaylistRow *row;
	guint64 id0, id1, id2;

	reset_state();
	add_entry("/tmp/a.mp3", "Bravo");
	add_entry("/tmp/b.mp3", "alpha");
	add_entry("/tmp/c.mp3", NULL);
	rows = playlist_snapshot_rows();
	g_assert_cmpuint(rows->len, ==, 3);
	row = g_ptr_array_index(rows, 0);
	id0 = row->id;
	row = g_ptr_array_index(rows, 1);
	id1 = row->id;
	row = g_ptr_array_index(rows, 2);
	id2 = row->id;
	g_assert_cmpuint(id0, !=, 0);
	g_assert_cmpuint(id1, !=, id0);
	g_assert_cmpuint(id2, !=, id1);
	g_assert_cmpint(playlist_get_position_for_id(id1), ==, 1);
	g_assert_cmpuint(playlist_get_id_at_position(2), ==, id2);
	playlist_rows_free(rows);

	playlist_delete_index(0);
	rows = playlist_snapshot_rows();
	g_assert_cmpuint(rows->len, ==, 2);
	row = g_ptr_array_index(rows, 0);
	g_assert_cmpuint(row->id, ==, id1);
	g_assert_cmpint(row->position, ==, 0);
	row = g_ptr_array_index(rows, 1);
	g_assert_cmpuint(row->id, ==, id2);
	g_assert_cmpint(playlist_get_position_for_id(id0), ==, -1);
	g_assert_cmpint(playlist_get_position_for_id(id1), ==, 0);
	g_assert_cmpint(playlist_get_position_for_id(id2), ==, 1);
	playlist_rows_free(rows);
	clear_playlist();
}

static void test_snapshot_100k_cancellable(void)
{
	GPtrArray *rows;
	PlaylistRow *first, *last;
	GCancellable *cancellable = g_cancellable_new();

	reset_state();
	add_many_entries(100000);
	g_cancellable_cancel(cancellable);
	g_assert_null(playlist_snapshot_rows_cancellable(cancellable));
	g_object_unref(cancellable);

	rows = playlist_snapshot_rows_cancellable(NULL);
	g_assert_nonnull(rows);
	g_assert_cmpuint(rows->len, ==, 100000);
	first = g_ptr_array_index(rows, 0);
	last = g_ptr_array_index(rows, 99999);
	g_assert_cmpint(first->position, ==, 0);
	g_assert_cmpint(last->position, ==, 99999);
	g_assert_cmpuint(first->id, !=, 0);
	g_assert_cmpuint(first->id, !=, last->id);
	g_assert_cmpstr(first->title, ==, "Track 00000");
	g_assert_cmpstr(last->title, ==, "Track 99999");
	playlist_rows_free(rows);
	clear_playlist();
}

static void test_set_info_identity_dispatches_identity_time_token(void)
{
	PlaybackIdentity identity;

	reset_state();
	add_entry("/tmp/a.mp3", "Original");
	playlist_set_current_locked(playlist->data);

	identity = fake_identity;
	change_after_identity_check = TRUE;
	dispatch_count = 0;

	playlist_set_info_identity(identity, "Stale", -1, 44100, 44100, 2);

	change_after_identity_check = FALSE;
	g_assert_cmpuint(dispatch_count, ==, 1);
	g_assert_cmpuint(dispatched_token.playback_id, ==, 1);
	g_assert_cmpuint(dispatched_token.state_token, ==, 1);
	g_assert_cmpuint(fake_identity.epoch, ==, 2);

	fake_identity = (PlaybackIdentity) { 1, 1 };
	fake_token = (PlaylistNotifyToken) { 1, 1 };
	clear_playlist();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/playlist-identity/stable-entry-identity",
			test_stable_entry_identity);
	g_test_add_func("/playlist-identity/snapshot-100k-cancellable",
			test_snapshot_100k_cancellable);
	g_test_add_func("/playlist-identity/set-info-identity-token",
			test_set_info_identity_dispatches_identity_time_token);
	return g_test_run();
}
