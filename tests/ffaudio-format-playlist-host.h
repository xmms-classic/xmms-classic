#ifndef FFAUDIO_FORMAT_PLAYLIST_HOST_H
#define FFAUDIO_FORMAT_PLAYLIST_HOST_H

#include "audio-fixture.h"
#include "input-harness.h"
#include "xmms.h"
#include "playlist_internal.h"

extern InputCapture capture;
extern int advances;
extern int clears;

void add_entry(const char *path);
gboolean pump_until(int position, int opens, gboolean stopped);
PlaylistEntry *playlist_entry_at(int position);
gint host_eof_writes(int index);
gint host_eof_count(void);
void setup_host(InputPlugin **plugin);
void teardown_host(InputPlugin *plugin);
void output_test_setup(void);
void output_test_teardown(void);

#endif
