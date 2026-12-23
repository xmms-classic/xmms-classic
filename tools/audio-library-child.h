#ifndef XMMS_AUDIO_LIBRARY_CHILD_H
#define XMMS_AUDIO_LIBRARY_CHILD_H

#include "audio-library.h"

#include <gmodule.h>
#include "xmms/plugin.h"

typedef struct
{
	GModule *module;
	InputPlugin *plugin;
	gchar *path;
} LoadedPlugin;

AudioLibraryOutcome audio_library_child_validate(const gchar *path,
						 GPtrArray *plugins);

#endif
