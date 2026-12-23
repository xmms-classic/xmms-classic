#ifndef XMMS_AUDIO_FIXTURE_EDIT_INTERNAL_H
#define XMMS_AUDIO_FIXTURE_EDIT_INTERNAL_H

#include "audio-fixture.h"

typedef enum
{
	CONTAINER_WAV,
	CONTAINER_MP4,
	CONTAINER_ADTS
} FixtureContainer;

typedef struct
{
	gsize offset;
	guint8 before[4];
	guint8 after[4];
} EditMark;

typedef struct
{
	gsize riff_size_pos;
	gsize fmt_pos, data_pos, list_pos;
	gsize end;
	gboolean has_fmt, has_data, has_list;
} WavLayout;

gboolean audio_fixture_read_file(const char *path, GByteArray **out,
				 GError **error);
gboolean audio_fixture_write_file(const char *path, const GByteArray *data,
				  GError **error);
gboolean audio_fixture_mp4_boxes(const guint8 *data, gsize start, gsize end,
				 const char *target, gsize *found,
				 gsize *found_size);
gboolean audio_fixture_mp4_validate(const guint8 *data, gsize len,
				    gboolean *mdat, gboolean *trailing_ok);
gboolean audio_fixture_wav_scan(const guint8 *data, gsize len,
				WavLayout *layout);
FixtureContainer audio_fixture_detect_container(const GByteArray *data);
void audio_fixture_fill_pattern(guint8 *dest, gsize count, guint32 seed);
gboolean audio_fixture_mp4_apply_edit(const GByteArray *clean,
				      GByteArray *out,
				      AudioFixtureEditKind kind, gsize count,
				      guint32 seed, GArray *marks,
				      GError **error);
gboolean audio_fixture_wav_apply_edit(const GByteArray *clean,
				      GByteArray *out,
				      AudioFixtureEditKind kind, gsize count,
				      guint32 seed, GArray *marks,
				      GError **error);
gboolean audio_fixture_adts_apply_edit(const GByteArray *clean,
				       GByteArray *out,
				       AudioFixtureEditKind kind, gsize count,
				       guint32 seed, GArray *marks,
				       GError **error);

#endif
