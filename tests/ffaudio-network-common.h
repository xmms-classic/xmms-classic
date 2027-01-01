#ifndef XMMS_FFAUDIO_NETWORK_COMMON_H
#define XMMS_FFAUDIO_NETWORK_COMMON_H

#include <glib.h>

GByteArray *ffaudio_network_wav(guint frames, guint channels);
GByteArray *ffaudio_network_mp3(guint frames);
GByteArray *ffaudio_network_mp3_format_change(void);
void ffaudio_register_network_plugin_tests(void);

#endif
