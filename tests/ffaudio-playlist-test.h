#ifndef FFAUDIO_PLAYLIST_TEST_H
#define FFAUDIO_PLAYLIST_TEST_H

#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "xmms.h"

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
void playlist_ffaudio_notify_register_tests(void);

#endif
