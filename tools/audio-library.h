#ifndef XMMS_AUDIO_LIBRARY_H
#define XMMS_AUDIO_LIBRARY_H

#include <glib.h>

typedef enum
{
	AUDIO_LIBRARY_FULLY_DECODED,
	AUDIO_LIBRARY_UNSUPPORTED,
	AUDIO_LIBRARY_METADATA_FAILURE,
	AUDIO_LIBRARY_DECODE_ERROR,
	AUDIO_LIBRARY_STALL,
	AUDIO_LIBRARY_CANCELLED,
} AudioLibraryOutcome;

typedef struct
{
	guint64 probed;
	guint64 fully_decoded;
	guint64 unsupported;
	guint64 metadata_failures;
	guint64 decode_errors;
	guint64 stalls;
	guint64 cancelled;
	guint64 skipped;
} AudioLibraryReport;

typedef struct
{
	gint requested;
} AudioLibraryCancel;

void audio_library_request_cancel(AudioLibraryCancel *cancel);
gboolean audio_library_cancelled(const AudioLibraryCancel *cancel);

typedef struct
{
	const char *const *plugin_dirs;
	guint n_plugin_dirs;
	guint timeout_ms;
	AudioLibraryCancel *cancel;
} AudioLibraryOptions;

gboolean audio_library_scan(const char *root,
			    const AudioLibraryOptions *options,
			    AudioLibraryReport *report, GError **error);

const char *audio_library_outcome_name(AudioLibraryOutcome outcome);

#endif
