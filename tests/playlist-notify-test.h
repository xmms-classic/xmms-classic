#ifndef PLAYLIST_NOTIFY_TEST_H
#define PLAYLIST_NOTIFY_TEST_H

#include <glib.h>
#include <pthread.h>
#include <string.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"
#include "playlist-model-test.h"

#define MAX_META_EVENTS 32
#define MAX_POS_EVENTS 64

typedef struct
{
	guint64 playback_id;
	gchar *filename;
	gchar *title;
	gint rate;
	gint freq;
	gint nch;
	gboolean cleared;
	gboolean on_main;
}
MetaEvent;

typedef struct
{
	MetaEvent events[MAX_META_EVENTS];
	gint count;
}
MetaCapture;

typedef struct
{
	guint64 playback_id;
	gint time_ms;
	gboolean on_main;
}
PosEvent;

typedef struct
{
	PosEvent events[MAX_POS_EVENTS];
	gint count;
}
PosCapture;

typedef struct
{
	GMutex mutex;
	GCond cond;
	gboolean pending;
	gboolean finished;
	gboolean has_identity;
	gboolean text;
	PlaybackIdentity identity;
	const char *title;
	gint length, rate, freq, nch;
}
InfoWorker;

void meta_capture_free(MetaCapture *capture);
void on_metadata(const PlaylistNotifyMetadata *metadata, gpointer user_data);
void on_position(const PlaylistNotifyPosition *position, gpointer user_data);
void pump_main(void);
void pump_for_ms(gint ms);
gboolean pump_until_count(gint *count, gint want, gint timeout_ms);
PlaylistEntry *set_current_at(gint pos);
gboolean current_title_is(const char *title);
void playlist_notify_test_set_main_thread(GThread *thread);
void info_worker_init(InfoWorker *worker, pthread_t *thread);
void info_worker_call_full(InfoWorker *worker, gboolean has_identity,
			   PlaybackIdentity identity, gboolean text,
			   const char *value);
void info_worker_call(InfoWorker *worker, const char *title);
void info_worker_call_id(InfoWorker *worker, PlaybackIdentity identity,
			 const char *title);
void info_worker_call_text_id(InfoWorker *worker, PlaybackIdentity identity,
			      const char *text);
void info_worker_free(InfoWorker *worker, pthread_t thread);
void test_notify_late_decoder_callback_rejected(void);
void test_notify_seek_invalidates_stale_results(void);

#endif
