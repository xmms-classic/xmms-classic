#ifndef FFAUDIO_PLAYLIST_TEST_H
#define FFAUDIO_PLAYLIST_TEST_H

#include <pthread.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "xmms.h"
#include "playlist_notify.h"

extern InputCapture capture;
extern int clears;
extern GThread *host_thread;

const char *current_title(void);

void add_entry(const char *path);
gchar *encode_track(AudioFixtureContext *ctx, const char *name,
		    guint frames, double frequency, const char *title,
		    GByteArray **expected);
gboolean pump_until(int position, int opens, gboolean stopped);
void setup_host(InputPlugin **plugin);
void teardown_host(InputPlugin *plugin);
void output_test_setup(void);
void output_test_teardown(void);
void output_test_register_tests(void);
void playlist_ffaudio_notify_register_tests(void);
void playlist_ffaudio_identity_register_tests(void);
void playlist_ffaudio_song_change_register_tests(void);
void playlist_ffaudio_eof_register_tests(void);
void playlist_ffaudio_import_register_tests(void);
void playlist_ffaudio_vis_register_tests(void);

typedef struct
{
	GMutex mutex;
	GCond cond;
	gboolean pending;
	gboolean finished;
	InputPlugin *plugin;
	gboolean has_identity;
	PlaybackIdentity identity;
	gboolean text;
	const char *value;
	gint length, rate, freq, nch;
}
CallbackWorker;

void callback_worker_init(CallbackWorker *worker, pthread_t *thread,
			  InputPlugin *plugin);
void callback_worker_call_full(CallbackWorker *worker, gboolean text,
			       gboolean has_identity, PlaybackIdentity identity,
			       const char *value);
void callback_worker_call(CallbackWorker *worker, gboolean text,
			  const char *value);
void callback_worker_call_id(CallbackWorker *worker, gboolean text,
			     PlaybackIdentity identity, const char *value);
void callback_worker_free(CallbackWorker *worker, pthread_t thread);

#endif
