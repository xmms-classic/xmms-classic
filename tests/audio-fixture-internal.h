#ifndef XMMS_AUDIO_FIXTURE_INTERNAL_H
#define XMMS_AUDIO_FIXTURE_INTERNAL_H

#include "audio-fixture.h"

struct AudioFixtureContext
{
	gchar *root;
	gchar *case_dir;
	gchar *label;
	gchar *rerun;
	gchar *tool_version;
	GHashTable *encoders;
	guint32 seed;
	guint case_index;
};

gchar *audio_fixture_argv_to_string(gchar **argv);
gboolean audio_fixture_run_command(gchar **argv, gchar **standard_output,
				   gsize *standard_length, GError **error);
gboolean audio_fixture_load_tool(AudioFixtureContext *ctx, GError **error);
gboolean audio_fixture_load_encoders(AudioFixtureContext *ctx, GError **error);
gboolean audio_fixture_ensure_case(AudioFixtureContext *ctx, GError **error);

#endif
