#include <glib/gstdio.h>
#include <string.h>
#include "audio-fixture-internal.h"
#include "audio-fixture-edit-internal.h"

static guint32 read_be32(const guint8 *p)
{
	return (guint32) p[0] << 24 | (guint32) p[1] << 16 |
		(guint32) p[2] << 8 | p[3];
}

static gboolean verify_edit(FixtureContainer container, AudioFixtureEditKind kind,
			    const GByteArray *clean, const GByteArray *result,
			    gsize count, guint32 seed, const GArray *marks,
			    GError **error)
{
	gsize expected_len = clean->len +
		(kind == AUDIO_FIXTURE_EDIT_TRAILING_DATA ? count : 0);

	if (result->len != expected_len)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "edit changed length to %u, expected %zu",
			    result->len, expected_len);
		return FALSE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_TRAILING_DATA)
	{
		if (memcmp(result->data, clean->data, clean->len) != 0)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "trailing-data edit modified clean bytes");
			return FALSE;
		}
		g_autofree guint8 *pattern = g_malloc(count);
		audio_fixture_fill_pattern(pattern, count, seed);
		if (memcmp(result->data + clean->len, pattern, count) != 0)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "trailing-data bytes do not match seeded pattern");
			return FALSE;
		}
		if (container == CONTAINER_MP4)
		{
			gboolean mdat = FALSE;
			if (!audio_fixture_mp4_validate(result->data, clean->len, &mdat, NULL) ||
			    !mdat)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "trailing-data MP4 no longer has valid boxes and mdat");
				return FALSE;
			}
		}
		else if (container == CONTAINER_WAV)
		{
			WavLayout layout;
			if (!audio_fixture_wav_scan(result->data, clean->len, &layout) ||
			    !layout.has_data)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "trailing-data WAV no longer has a data chunk");
				return FALSE;
			}
		}
		return TRUE;
	}
	for (gsize i = 0; i < clean->len; i++)
	{
		gboolean marked = FALSE;
		for (guint m = 0; m < marks->len; m++)
		{
			EditMark *mark = &g_array_index(marks, EditMark, m);
			if (i >= mark->offset && i < mark->offset + 4)
			{
				marked = TRUE;
				break;
			}
		}
		if (!marked && result->data[i] != clean->data[i])
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "edit changed byte %zu outside intended structure", i);
			return FALSE;
		}
	}
	for (guint m = 0; m < marks->len; m++)
	{
		EditMark *mark = &g_array_index(marks, EditMark, m);
		if (memcmp(result->data + mark->offset, mark->after, 4) != 0 ||
		    memcmp(clean->data + mark->offset, mark->after, 4) == 0)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "edit did not reach offset %zu as intended", mark->offset);
			return FALSE;
		}
	}
	if (container == CONTAINER_MP4)
	{
		gsize offset = 0, size = 0;
		if (kind == AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG &&
		    audio_fixture_mp4_boxes(result->data, 0, result->len, "udta", &offset, &size))
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "broken-optional-tag left an MP4 udta box");
			return FALSE;
		}
		if (kind == AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE &&
		    read_be32(result->data) <= result->len)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "damage-required-structure left a plausible MP4 box size");
			return FALSE;
		}
	}
	else if (container == CONTAINER_WAV)
	{
		WavLayout layout;
		if (!audio_fixture_wav_scan(result->data, result->len, &layout))
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "edit broke WAV chunk structure");
			return FALSE;
		}
		if (kind == AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG && layout.has_list)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "broken-optional-tag left a WAV LIST chunk");
			return FALSE;
		}
		if (kind == AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE &&
		    layout.has_fmt)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "damage-required-structure left a WAV fmt chunk");
			return FALSE;
		}
	}
	else if (container == CONTAINER_ADTS &&
		 kind == AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE &&
		 result->data[0] == 0xff && (result->data[1] & 0xf6) == 0xf0)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "damage-required-structure left an ADTS sync word");
		return FALSE;
	}
	return TRUE;
}

gchar *audio_fixture_derive(AudioFixtureContext *ctx, const char *clean_path,
			    const char *name, AudioFixtureEditKind kind,
			    gsize bytes, guint32 seed, GError **error)
{
	const AudioFixtureEditInfo *info = audio_fixture_edit_info(kind);
	if (!info)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "unknown fixture edit");
		return NULL;
	}
	if (!ctx->case_dir)
		audio_fixture_begin_case(ctx, "case");
	if (!audio_fixture_tool_version(ctx))
		return NULL;
	g_autofree gchar *ffmpeg = g_find_program_in_path("ffmpeg");
	if (!ffmpeg)
	{
		g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_NOENT,
			    "ffmpeg CLI not found in PATH; install ffmpeg to generate audio fixtures");
		return NULL;
	}
	GByteArray *clean = NULL;
	if (!audio_fixture_read_file(clean_path, &clean, error))
		return NULL;
	guint32 used_seed = seed ? seed : ctx->seed;
	gsize count = bytes ? bytes : info->default_bytes;
	FixtureContainer container = audio_fixture_detect_container(clean);
	GByteArray *out = g_byte_array_sized_new(clean->len + count);
	g_byte_array_append(out, clean->data, clean->len);
	GArray *marks = g_array_new(FALSE, FALSE, sizeof(EditMark));
	gboolean ok = FALSE;

	switch (container)
	{
	case CONTAINER_WAV:
		ok = audio_fixture_wav_apply_edit(clean, out, kind, count, used_seed, marks, error);
		break;
	case CONTAINER_MP4:
		ok = audio_fixture_mp4_apply_edit(clean, out, kind, count, used_seed, marks, error);
		break;
	case CONTAINER_ADTS:
		ok = audio_fixture_adts_apply_edit(clean, out, kind, count, used_seed, marks, error);
		break;
	}
	if (!ok)
		goto done;
	gchar *dest = g_build_filename(ctx->case_dir, name, NULL);
	if (!audio_fixture_write_file(dest, out, error))
		goto done;
	GByteArray *check = NULL;
	if (!audio_fixture_read_file(dest, &check, error))
		goto done;
	ok = verify_edit(container, kind, clean, check, count, used_seed, marks, error);
	g_byte_array_unref(check);
	if (!ok)
		goto done;
	g_test_message("audio-fixture: recipe=\"%s\"; tool=\"%s\"; mutation=\"%s\"; expectation=\"%s\"; seed=0x%08x; changed=\"%s\"; rerun=\"%s\"",
		       ctx->label, audio_fixture_tool_version(ctx), info->name,
		       info->expectation_text, used_seed, info->changed_structure,
		       audio_fixture_rerun_command(ctx));
	g_byte_array_unref(out);
	g_array_unref(marks);
	g_byte_array_unref(clean);
	return dest;
done:
	g_byte_array_unref(out);
	g_array_unref(marks);
	g_byte_array_unref(clean);
	g_free(dest);
	return NULL;
}

gboolean audio_fixture_edit_equivalent(AudioFixtureContext *ctx,
				       const char *clean_path,
				       const char *edited_path,
				       GError **error)
{
	AudioFixtureDecoded clean = { 0 }, edited = { 0 };
	gboolean ok = FALSE;

	if (!audio_fixture_decode(ctx, clean_path, &clean, error) ||
	    !audio_fixture_decode(ctx, edited_path, &edited, error))
		goto done;
	if (clean.channels != edited.channels ||
	    clean.sample_rate != edited.sample_rate ||
	    clean.frames != edited.frames ||
	    clean.pcm->len != edited.pcm->len ||
	    memcmp(clean.pcm->data, edited.pcm->data, clean.pcm->len) != 0)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "decoded audio differs between %s and %s",
			    clean_path, edited_path);
		goto done;
	}
	ok = TRUE;
done:
	audio_fixture_decoded_clear(&clean);
	audio_fixture_decoded_clear(&edited);
	return ok;
}
