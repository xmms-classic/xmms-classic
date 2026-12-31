#include "file_info.h"

#include "../file-info.h"

typedef struct
{
	FfInput *input;
} FfFileInfoResult;

typedef struct
{
	gchar *path;
	const FfPolicy *policy;
} FfFileInfoJob;

static gpointer ff_file_info_probe(gpointer data, GCancellable *cancel)
{
	FfFileInfoJob *job = data;
	FfInput *input;
	FfFileInfoResult *result;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	if (ff_input_open(job->path, job->policy, NULL, &input) < 0)
		return NULL;
	if (g_cancellable_is_cancelled(cancel))
	{
		ff_input_close(input);
		return NULL;
	}
	result = g_new0(FfFileInfoResult, 1);
	result->input = input;
	return result;
}

static void ff_file_info_apply(gpointer data, CodecFileInfo *info)
{
	FfFileInfoResult *result = data;

	if (!result || !result->input)
		return;
	*info = (CodecFileInfo) {
		.tags = &result->input->tags,
		.duration_ms = ff_metadata_duration_int(result->input->duration_ms),
		.bitrate_bps = ff_metadata_bitrate_int(result->input->bitrate_bps),
		.sample_rate = result->input->sample_rate,
		.channels = result->input->channels,
	};
}

static void ff_file_info_free(gpointer data)
{
	FfFileInfoResult *result = data;

	if (!result)
		return;
	if (result->input)
		ff_input_close(result->input);
	g_free(result);
}

static void ff_file_info_job_free(gpointer data)
{
	FfFileInfoJob *job = data;

	if (!job)
		return;
	g_free(job->path);
	g_free(job);
}

void ff_input_file_info_box_async(const char *path, const FfPolicy *policy)
{
	const CodecFileInfo pending = { .duration_ms = -1, .bitrate_bps = -1 };
	FfFileInfoJob *job = g_new0(FfFileInfoJob, 1);

	job->path = g_strdup(path);
	job->policy = policy;
	codec_file_info_box_async(path, ff_file_info_probe, job,
				  ff_file_info_job_free, ff_file_info_apply,
				  ff_file_info_free, &pending);
}
