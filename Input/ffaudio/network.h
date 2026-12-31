#ifndef XMMS_FFAUDIO_NETWORK_H
#define XMMS_FFAUDIO_NETWORK_H

#include <glib.h>
#include "../ffmpeg/probe.h"
#include "config.h"

typedef void (*FfAudioMetadataCallback)(gpointer user_data,
					const gchar *title);

gboolean ffaudio_is_network_url(const char *path);
gboolean ffaudio_claim_url(const char *path);
gchar *ffaudio_url_title(const InputTags *tags, const char *url,
			 const FfAudioConfig *config);
int ffaudio_open_network(const char *url, const FfAudioConfig *config,
			 FfCancel *cancel, FfAudioMetadataCallback metadata,
			 gpointer metadata_userdata, FfInput **out);

#endif
