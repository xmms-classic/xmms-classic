#include "playlist-notify-test.h"

static GThread *test_main_thread;

void playlist_notify_test_set_main_thread(GThread *thread)
{
	test_main_thread = thread;
}

void meta_capture_free(MetaCapture *capture)
{
	gint i;

	for (i = 0; i < capture->count; i++)
	{
		g_free(capture->events[i].filename);
		g_free(capture->events[i].title);
	}
	memset(capture, 0, sizeof *capture);
}

void on_metadata(const PlaylistNotifyMetadata *metadata,
			gpointer user_data)
{
	MetaCapture *capture = user_data;
	MetaEvent *event;

	if (capture->count >= MAX_META_EVENTS)
		return;
	event = &capture->events[capture->count++];
	memset(event, 0, sizeof *event);
	event->on_main = g_thread_self() == test_main_thread;
	if (!metadata)
	{
		event->cleared = TRUE;
		return;
	}
	event->playback_id = metadata->playback_id;
	event->filename = g_strdup(metadata->filename);
	event->title = g_strdup(metadata->title);
	event->rate = metadata->rate;
	event->freq = metadata->freq;
	event->nch = metadata->nch;
}

void on_position(const PlaylistNotifyPosition *position,
			gpointer user_data)
{
	PosCapture *capture = user_data;
	PosEvent *event;

	if (capture->count >= MAX_POS_EVENTS)
		return;
	event = &capture->events[capture->count++];
	event->playback_id = position->playback_id;
	event->time_ms = position->time_ms;
	event->on_main = g_thread_self() == test_main_thread;
}

void pump_main(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

void pump_for_ms(gint ms)
{
	gint64 deadline = g_get_monotonic_time() + ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		pump_main();
		g_usleep(1000);
	}
	pump_main();
}

gboolean pump_until_count(gint *count, gint want, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() + timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (*count < want && g_get_monotonic_time() < deadline)
	{
		pump_main();
		g_usleep(1000);
	}
	pump_main();
	return *count >= want;
}

PlaylistEntry *set_current_at(gint pos)
{
	PlaylistEntry *entry;

	PL_LOCK();
	entry = g_list_nth_data(playlist, pos);
	playlist_set_current_locked(entry);
	PL_UNLOCK();
	return entry;
}

gboolean current_title_is(const char *title)
{
	const char *current;
	gboolean equal;

	PL_LOCK();
	current = playlist_current_locked() ?
		playlist_current_locked()->title : NULL;
	equal = g_strcmp0(current, title) == 0;
	PL_UNLOCK();
	return equal;
}

