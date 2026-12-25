#ifndef XMMS_FFAUDIO_NETWORK_COMMON_H
#define XMMS_FFAUDIO_NETWORK_COMMON_H

#include <glib.h>

GByteArray *ffaudio_network_wav(guint frames, guint channels);
void ffaudio_register_network_plugin_tests(void);

#endif
