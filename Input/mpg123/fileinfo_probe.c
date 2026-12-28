#include "fileinfo_probe.h"

#include <string.h>

struct id3v2tag_t *mpg123_file_info_get_id3v2(FILE *file)
{
	struct id3_tag *id3;
	struct id3v2tag_t *tag;

	if (!file)
		return NULL;
	fseek(file, 0, SEEK_SET);
	id3 = id3_open_fp(file, 0);
	if (!id3)
		return NULL;
	tag = mpg123_id3v2_get(id3);
	id3_close(id3);
	return tag;
}

void mpg123_file_info_result_free(gpointer data)
{
	Mpg123FileInfoResult *result = data;

	if (!result)
		return;
	if (result->id3v2)
		mpg123_id3v2_destroy(result->id3v2);
	g_free(result);
}

Mpg123FileInfoResult *mpg123_file_info_probe(const char *filename,
					     gboolean disable_id3v2,
					     GCancellable *cancel)
{
	Mpg123FileInfoResult *result;
	FILE *fh;
	guint8 *buf = NULL;
	long pos;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	fh = fopen(filename, "rb");
	if (!fh)
		return NULL;
	result = g_new0(Mpg123FileInfoResult, 1);
	if (!disable_id3v2)
		result->id3v2 = mpg123_file_info_get_id3v2(fh);
	fseek(fh, -sizeof (result->tag), SEEK_END);
	if (fread(&result->tag, 1, sizeof (result->tag), fh) ==
	    sizeof (result->tag) && !strncmp(result->tag.tag, "TAG", 3))
		result->id3_found = TRUE;
	rewind(fh);
	if (!mpg123_get_first_frame(fh, &result->frame, &buf))
	{
		fclose(fh);
		return result;
	}
	if (g_cancellable_is_cancelled(cancel))
	{
		g_free(buf);
		fclose(fh);
		mpg123_file_info_result_free(result);
		return NULL;
	}
	result->frame_found = TRUE;
	pos = ftell(fh);
	fseek(fh, 0, SEEK_END);
	result->filesize = ftell(fh);
	if (mpg123_get_xing_header(&result->xing_header, buf))
	{
		result->xing = TRUE;
		result->num_frames = result->xing_header.frames;
	}
	else
		result->num_frames =
			((result->filesize - pos -
			  (result->id3_found ? 128 : 0)) /
			 mpg123_compute_bpf(&result->frame)) + 1;
	g_free(buf);
	fclose(fh);
	return result;
}
