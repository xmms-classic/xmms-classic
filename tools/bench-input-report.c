#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "bench-input-report.h"

static void j_key(GString *j, gboolean *first, const char *key)
{
	if (!*first)
		g_string_append_c(j, ',');
	*first = FALSE;
	g_string_append(j, "\n  \"");
	g_string_append(j, key);
	g_string_append(j, "\": ");
}

static void j_str(GString *j, const char *text)
{
	const unsigned char *p = (const unsigned char *) (text ? text : "");

	g_string_append_c(j, '"');
	for (; *p; p++)
	{
		switch (*p)
		{
		case '"': g_string_append(j, "\\\""); break;
		case '\\': g_string_append(j, "\\\\"); break;
		case '\n': g_string_append(j, "\\n"); break;
		case '\r': g_string_append(j, "\\r"); break;
		case '\t': g_string_append(j, "\\t"); break;
		default:
			if (*p < 0x20)
				g_string_append_printf(j, "\\u%04x", *p);
			else
				g_string_append_c(j, *p);
		}
	}
	g_string_append_c(j, '"');
}

typedef struct
{
	GPtrArray *from, *to;
} Redaction;

static void redaction_add(Redaction *redaction, const char *line)
{
	gchar **parts = g_strsplit(line, "\t", 2);
	if (!parts[0] || !parts[1])
	{
		g_strfreev(parts);
		return;
	}
	gsize from_len = 0, to_len = 0;
	guchar *from_raw = g_base64_decode(parts[0], &from_len);
	guchar *to_raw = g_base64_decode(parts[1], &to_len);
	if (from_len > 0 && from_raw && to_raw)
	{
		g_ptr_array_add(redaction->from,
				g_strndup((const gchar *) from_raw, from_len));
		g_ptr_array_add(redaction->to,
				g_strndup((const gchar *) to_raw, to_len));
	}
	g_free(from_raw);
	g_free(to_raw);
	g_strfreev(parts);
}

static void redaction_init(Redaction *redaction)
{
	redaction->from = g_ptr_array_new_with_free_func(g_free);
	redaction->to = g_ptr_array_new_with_free_func(g_free);
	const gchar *encoded = g_getenv("XMMS_BENCH_REDACT");
	if (!encoded || !*encoded)
		return;
	gchar **lines = g_strsplit(encoded, "\n", -1);
	for (gchar **line = lines; *line; line++)
		if (**line)
			redaction_add(redaction, *line);
	g_strfreev(lines);
}

static void redaction_clear(Redaction *redaction)
{
	g_ptr_array_unref(redaction->from);
	g_ptr_array_unref(redaction->to);
}

static gchar *redaction_apply(const Redaction *redaction, const char *text)
{
	gchar *out = g_strdup(text ? text : "");
	for (guint i = 0; i < redaction->from->len; i++)
	{
		const gchar *from = g_ptr_array_index(redaction->from, i);
		const gchar *to = g_ptr_array_index(redaction->to, i);
		if (!from || !*from || !to)
			continue;
		gchar **parts = g_strsplit(out, from, -1);
		g_free(out);
		out = g_strjoinv(to, parts);
		g_strfreev(parts);
	}
	return out;
}

static void j_field_str(GString *j, gboolean *first, const char *key,
			const char *value, const Redaction *redaction)
{
	j_key(j, first, key);
	if (value)
	{
		gchar *redacted = redaction_apply(redaction, value);
		j_str(j, redacted);
		g_free(redacted);
	}
	else
		g_string_append(j, "null");
}

static void j_field_num(GString *j, gboolean *first, const char *key,
			double value)
{
	j_key(j, first, key);
	if (value == (gint64) value)
		g_string_append_printf(j, "%.0f", value);
	else
		g_string_append_printf(j, "%.3f", value);
}

static void j_field_int(GString *j, gboolean *first, const char *key,
			gint64 value)
{
	j_key(j, first, key);
	g_string_append_printf(j, "%" G_GINT64_FORMAT, value);
}

static void j_field_bool(GString *j, gboolean *first, const char *key,
			 int value)
{
	j_key(j, first, key);
	g_string_append(j, value ? "true" : "false");
}

static void j_field_array(GString *j, gboolean *first, const char *key,
			  const double *values, int count, double scale)
{
	j_key(j, first, key);
	g_string_append_c(j, '[');
	for (int i = 0; i < count; i++)
	{
		if (i)
			g_string_append_c(j, ',');
		g_string_append_printf(j, "%.9g", values[i] * scale);
	}
	g_string_append_c(j, ']');
}

gboolean bench_report_write(const BenchReport *r)
{
	const InputCapture *capture = r->capture;
	gsize pcm_len = capture->pcm ? capture->pcm->len : 0;
	int channels = capture->channels > 0 ? capture->channels : 2;
	int rate = capture->rate > 0 ? capture->rate : 1;
	guint64 frames = pcm_len / (2u * channels);
	int peak = 0;
	double rms = 0;
	int channel_peak[2] = { 0, 0 };
	double channel_sum[2] = { 0, 0 };
	double channel_rms[2] = { 0, 0 };
	gboolean format_ok = TRUE, duration_ok = TRUE, ref_exact = FALSE;
	gint64 ref_diff_bytes = -1, ref_first_diff = -1;
	int ref_max_diff = -1;
	gboolean seek_ref_exact = FALSE;
	gint64 seek_ref_diff = -1, seek_ref_offset = -1;
	int seek_ref_max_diff = -1;
	gboolean ok = r->ok;
	const char *error = r->error;
	gchar *sha = NULL;
	Redaction redaction;

	redaction_init(&redaction);

	if (pcm_len > 0)
	{
		GChecksum *sum = g_checksum_new(G_CHECKSUM_SHA256);
		g_checksum_update(sum, capture->pcm->data, pcm_len);
		sha = g_strdup(g_checksum_get_string(sum));
		g_checksum_free(sum);
	}
	if (r->expected_rate && capture->rate != r->expected_rate)
		format_ok = FALSE;
	if (r->expected_channels && capture->channels != r->expected_channels)
		format_ok = FALSE;
	if (capture->format != FMT_S16_NE && capture->format != FMT_S16_LE)
		format_ok = FALSE;
	if (pcm_len == 0)
		format_ok = FALSE;
	if (r->expected_ms > 0 && pcm_len > 0)
	{
		gint64 want = (gint64) r->expected_ms * rate / 1000;
		gint64 tol = (gint64) r->duration_tolerance_ms * rate / 1000;
		gint64 diff = (gint64) frames - want;
		if (diff < 0)
			diff = -diff;
		if (diff > tol)
			duration_ok = FALSE;
	}
	if (pcm_len >= 2)
	{
		const gint16 *samples = (const gint16 *) capture->pcm->data;
		gsize n = pcm_len / 2;
		double sum_sq = 0;
		for (gsize i = 0; i < n; i++)
		{
			int v = samples[i];
			int a = v < 0 ? -v : v;
			int c = MIN((int) (i % channels), 1);
			if (a > peak)
				peak = a;
			if (a > channel_peak[c])
				channel_peak[c] = a;
			channel_sum[c] += (double) v * v;
			sum_sq += (double) v * v;
		}
		rms = sqrt(sum_sq / n);
		for (int c = 0; c < 2; c++)
		{
			gsize count = (n + channels - 1 - c) / channels;
			channel_rms[c] = count ? sqrt(channel_sum[c] / count) : 0;
		}
	}
	if (r->ref_data)
	{
		ref_exact = (r->ref_len == pcm_len);
		gsize common = MIN(r->ref_len, pcm_len);
		ref_diff_bytes = 0;
		for (gsize i = 0; i < common; i++)
		{
			if (capture->pcm->data[i] != r->ref_data[i])
			{
				if (ref_first_diff < 0)
					ref_first_diff = i;
				ref_diff_bytes++;
			}
		}
		if (r->ref_len != pcm_len)
			ref_exact = FALSE;
		ref_diff_bytes += (gint64) (r->ref_len > pcm_len ?
					    r->ref_len - pcm_len : pcm_len - r->ref_len);
		if (ref_diff_bytes != 0)
			ref_exact = FALSE;
		if (!ref_exact)
		{
			const gint16 *a = (const gint16 *) capture->pcm->data;
			const gint16 *b = (const gint16 *) r->ref_data;
			gsize n = common / 2;
			ref_max_diff = 0;
			for (gsize i = 0; i < n; i++)
			{
				int d = (int) a[i] - (int) b[i];
				if (d < 0)
					d = -d;
				if (d > ref_max_diff)
					ref_max_diff = d;
			}
		}
	}
	if (!strcmp(r->mode, "seek") && r->ref_data && r->seek_data &&
	    r->seek_data->len > 0)
	{
		seek_ref_offset = r->seek_target_ms * rate * channels * 2 / 1000;
		seek_ref_exact = seek_ref_offset >= 0 &&
			(gsize) seek_ref_offset + r->seek_data->len <= r->ref_len;
		if (seek_ref_exact)
		{
			seek_ref_diff = 0;
			seek_ref_max_diff = 0;
			const gint16 *a = (const gint16 *) r->seek_data->data;
			const gint16 *b =
				(const gint16 *) (r->ref_data + seek_ref_offset);
			gsize n = r->seek_data->len / 2;
			for (gsize i = 0; i < n; i++)
			{
				if (a[i] != b[i])
				{
					seek_ref_exact = FALSE;
					seek_ref_diff++;
				}
				int d = (int) a[i] - (int) b[i];
				if (d < 0)
					d = -d;
				if (d > seek_ref_max_diff)
					seek_ref_max_diff = d;
			}
		}
	}
	if (r->ref_data && r->require_exact &&
	    !(!strcmp(r->mode, "seek") ? seek_ref_exact : ref_exact))
	{
		ok = FALSE;
		if (!error)
			error = "PCM does not match reference";
	}

	GString *j = g_string_new("{");
	gboolean first = TRUE;
	j_field_str(j, &first, "module", r->module, &redaction);
	j_field_str(j, &first, "file", r->file, &redaction);
	j_field_str(j, &first, "mode", r->mode, &redaction);
	j_field_bool(j, &first, "processing_enabled", r->processing_enabled);
	j_field_bool(j, &first, "eq_applied", r->eq_applied);
	if (r->eq_enabled)
	{
		j_field_str(j, &first, "eq_interface", r->eq_interface, &redaction);
		j_field_str(j, &first, "eq_curve", r->eq_curve, &redaction);
		j_field_str(j, &first, "eq_units", r->eq_units, &redaction);
		j_field_num(j, &first, "eq_preamp", r->eq_preamp);
		j_field_array(j, &first, "eq_bands", r->eq_bands, 10, 1.0);
		if (r->eq_band_hz_valid)
			j_field_array(j, &first, "eq_band_hz", r->eq_band_hz,
				      10, 1.0);
	}
	j_field_bool(j, &first, "claimed", r->claimed);
	j_field_num(j, &first, "claim_ms", r->claim_ms);
	j_field_num(j, &first, "play_call_ms", r->play_call_ms);
	j_field_num(j, &first, "first_pcm_ms", r->first_pcm_ms);
	j_field_num(j, &first, "eof_ms", r->eof_ms);
	j_field_num(j, &first, "stop_ms", r->stop_ms);
	j_field_num(j, &first, "total_ms", r->total_ms);
	j_field_int(j, &first, "seek_target_ms", r->seek_target_ms);
	j_field_num(j, &first, "seek_call_ms", r->seek_call_ms);
	j_field_num(j, &first, "seek_to_first_pcm_ms", r->seek_to_first_pcm_ms);
	j_field_int(j, &first, "seek_position_ms", r->seek_position_ms);
	j_field_bool(j, &first, "seek_first_pcm_seen", r->seek_first_pcm_seen);
	j_field_str(j, &first, "description", r->description, &redaction);
	j_field_int(j, &first, "opens", capture->opens);
	j_field_int(j, &first, "closes", capture->closes);
	j_field_int(j, &first, "info_calls", capture->info_calls);
	j_field_int(j, &first, "rate", capture->rate);
	j_field_int(j, &first, "channels", capture->channels);
	j_field_str(j, &first, "format",
		    capture->format == FMT_S16_NE ? "S16_NE" :
		    capture->format == FMT_S16_LE ? "S16_LE" : "other",
		    &redaction);
	j_field_str(j, &first, "title", capture->title, &redaction);
	j_field_int(j, &first, "length_ms", capture->length);
	j_field_int(j, &first, "bitrate", capture->bitrate);
	j_field_int(j, &first, "pcm_bytes", (gint64) pcm_len);
	j_field_int(j, &first, "frames", (gint64) frames);
	j_field_str(j, &first, "pcm_sha256", sha, &redaction);
	j_field_int(j, &first, "pcm_peak", peak);
	j_field_num(j, &first, "pcm_rms", rms);
	j_field_int(j, &first, "left_peak", channel_peak[0]);
	j_field_int(j, &first, "right_peak", channel_peak[1]);
	j_field_num(j, &first, "left_rms", channel_rms[0]);
	j_field_num(j, &first, "right_rms", channel_rms[1]);
	j_field_bool(j, &first, "format_ok", format_ok);
	j_field_bool(j, &first, "duration_ok", duration_ok);
	if (r->ref_data)
	{
		j_field_bool(j, &first, "reference_exact", ref_exact);
		j_field_int(j, &first, "reference_diff_bytes", ref_diff_bytes);
		j_field_int(j, &first, "reference_first_diff", ref_first_diff);
		j_field_int(j, &first, "reference_max_sample_diff", ref_max_diff);
	}
	if (!strcmp(r->mode, "seek") && r->ref_data)
	{
		j_field_int(j, &first, "seek_reference_offset", seek_ref_offset);
		j_field_bool(j, &first, "seek_reference_exact", seek_ref_exact);
		j_field_int(j, &first, "seek_reference_diff_samples", seek_ref_diff);
		j_field_int(j, &first, "seek_reference_max_sample_diff",
			    seek_ref_max_diff);
	}
	j_field_bool(j, &first, "ok", ok);
	j_field_str(j, &first, "error", error, &redaction);
	g_string_append(j, "\n}\n");
	if (r->json_path)
		g_file_set_contents(r->json_path, j->str, -1, NULL);
	else
		fputs(j->str, stdout);
	redaction_clear(&redaction);
	g_free(sha);
	g_string_free(j, TRUE);
	return ok;
}
