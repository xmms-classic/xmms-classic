#ifndef XMMS_FFAUDIO_NOTIFY_H
#define XMMS_FFAUDIO_NOTIFY_H

#include <glib.h>
#include "xmms/plugin.h"

void ffaudio_notify_register(OutputPlugin *out);
void ffaudio_notify_unregister(OutputPlugin *out);
void ffaudio_notify_signal(void);
int ffaudio_notify_wait_space(OutputPlugin *out, int stride, GMutex *lock,
			      GCond *changed);

#endif
