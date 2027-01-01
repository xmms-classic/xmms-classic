#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "input-harness.h"
#include "bench-input-report.h"
#include "bench-input-eq.h"

typedef enum
{
	MODE_UNPACED,
	MODE_PACED,
	MODE_SEEK,
	MODE_NET_STARTUP,
	MODE_NET_STALL,
} Mode;

typedef struct
{
	GMutex lock;
	GCond cond;
	OutputPlugin original;
	InputCapture *capture;
	Mode mode;
	gboolean stopping;
	gint64 play_start, first_pcm, seek_start, seek_first;
	gboolean first_seen, seek_requested, seek_done, seek_first_seen;
	int seek_target_ms;
	gint64 sink_start, sink_written;
	int sink_capacity, sink_bytes_per_sec;
	GByteArray *seek_first_data;
	int seek_position_ms;
} Run;

static Run run;

static double elapsed_ms(gint64 start)
{
	return (g_get_monotonic_time() - start) / 1000.0;
}

static gint64 paced_buffered(gint64 now)
{
	gint64 consumed = 0;
	gint64 buffered;

	if (run.sink_start)
		consumed = (now - run.sink_start) * run.sink_bytes_per_sec / 1000000;
	buffered = run.sink_written - consumed;
	return buffered > 0 ? buffered : 0;
}

static void mark_first_locked(gint64 now)
{
	if (run.first_seen)
		return;
	run.first_seen = TRUE;
	run.first_pcm = now;
	if (run.mode == MODE_PACED)
	{
		run.sink_start = now;
		run.sink_bytes_per_sec = run.capture->rate *
			run.capture->channels * 2;
	}
	g_cond_broadcast(&run.cond);
}

static void bench_write(void *data, int size)
{
	gint64 now;
	gboolean accept = FALSE;
	gboolean seek_first = FALSE;

	g_mutex_lock(&run.lock);
	for (;;)
	{
		now = g_get_monotonic_time();
		if (run.stopping)
		{
			g_mutex_unlock(&run.lock);
			return;
		}
		if (!run.first_seen)
		{
			mark_first_locked(now);
			accept = TRUE;
			break;
		}
		if (run.mode == MODE_SEEK && !run.seek_done)
		{
			if (run.seek_requested)
			{
				g_mutex_unlock(&run.lock);
				return;
			}
			g_cond_wait_until(&run.cond, &run.lock, now + 10000);
			continue;
		}
		if (run.mode == MODE_PACED)
		{
			gint64 buffered = paced_buffered(now);
			if (run.sink_written == 0 || buffered + size <= run.sink_capacity)
			{
				accept = TRUE;
				break;
			}
			g_cond_wait_until(&run.cond, &run.lock, now + 10000);
			continue;
		}
		accept = TRUE;
		break;
	}
	if (accept && run.mode == MODE_SEEK && run.seek_done && !run.seek_first_seen)
	{
		run.seek_first_seen = TRUE;
		run.seek_first = now;
		if (!run.seek_first_data)
			run.seek_first_data = g_byte_array_new();
		g_byte_array_append(run.seek_first_data, data, size);
		seek_first = TRUE;
		g_cond_broadcast(&run.cond);
	}
	if (accept)
	{
		run.original.write_audio(data, size);
		if (run.mode == MODE_PACED)
			run.sink_written += size;
		if (seek_first)
			run.seek_position_ms =
				run.original.written_time
					? run.original.written_time() : 0;
	}
	g_mutex_unlock(&run.lock);
}

static void bench_flush(int time)
{
	g_mutex_lock(&run.lock);
	run.original.flush(time);
	if (run.mode == MODE_SEEK && run.seek_requested &&
	    time == run.seek_target_ms && !run.seek_done)
	{
		run.seek_done = TRUE;
		g_cond_broadcast(&run.cond);
	}
	g_mutex_unlock(&run.lock);
}

static int bench_buffer_free(void)
{
	int free_bytes;

	g_mutex_lock(&run.lock);
	if (run.mode != MODE_PACED)
	{
		free_bytes = run.original.buffer_free();
	}
	else
	{
		gint64 now = g_get_monotonic_time();
		gint64 buffered = paced_buffered(now);
		if (!run.sink_start)
			buffered = 0;
		free_bytes = (int) (run.sink_capacity - buffered);
		if (free_bytes < 0)
			free_bytes = 0;
	}
	g_mutex_unlock(&run.lock);
	return free_bytes;
}

static int bench_buffer_playing(void)
{
	int playing;

	g_mutex_lock(&run.lock);
	playing = run.mode == MODE_PACED && !run.stopping ? TRUE :
		run.original.buffer_playing();
	g_mutex_unlock(&run.lock);
	return playing;
}

static gboolean wait_flag(gboolean *flag, int timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() + (gint64) timeout_ms * 1000;
	gboolean ok = TRUE;

	g_mutex_lock(&run.lock);
	while (!*flag && ok)
	{
		if (g_get_monotonic_time() >= deadline)
			ok = FALSE;
		else
			g_cond_wait_until(&run.cond, &run.lock, deadline);
	}
	g_mutex_unlock(&run.lock);
	return ok;
}

static void install_output(InputPlugin *plugin, InputCapture *capture, Mode mode)
{
	run.capture = capture;
	run.mode = mode;
	run.original = *plugin->output;
	plugin->output->write_audio = bench_write;
	plugin->output->flush = bench_flush;
	plugin->output->buffer_free = bench_buffer_free;
	plugin->output->buffer_playing = bench_buffer_playing;
}

int main(int argc, char **argv)
{
	const char *module = NULL, *file = NULL, *json_out = NULL;
	const char *ref_path = NULL, *pcm_out = NULL;
	const char *mode_name = "unpaced";
	Mode mode = MODE_UNPACED;
	int paced_ms = 2000, seek_sec = 10, stall_ms = 250;
	int timeout_ms = 5000, wait_end_ms = 30000;
	int expected_rate = 0, expected_channels = 0, expected_ms = 0;
	int duration_tol_ms = 0, require_exact = 0;
	BenchEq eq;
	InputCapture capture = { 0 };
	InputPlugin *plugin;
	gchar *ref_data = NULL;
	gsize ref_len = 0;
	gchar *error = NULL;
	gint64 play_start, stop_start, stop_end = 0, eof_end = 0;
	gint64 first_pcm_at = 0, seek_start = 0, seek_first = 0;
	gdouble stop_ms = 0, seek_call_ms = 0, seek_first_ms = -1;
	double first_pcm_ms = 0, eof_ms = 0, total_ms, claim_ms = 0;
	double play_call_ms, paced_deadline;
	int eof_status = -99, claimed = FALSE;
	int seek_position = 0, status_ok = 1;
	gboolean first_ok = TRUE, seek_ok = FALSE;
	GByteArray *seek_data = NULL;

	bench_eq_init(&eq);
	for (int i = 1; i < argc; i++)
	{
		if (bench_eq_option(&eq, argc, argv, &i))
			continue;
		const char *a = argv[i];
		if (!strcmp(a, "--module") && i + 1 < argc)
			module = argv[++i];
		else if (!strcmp(a, "--file") && i + 1 < argc)
			file = argv[++i];
		else if (!strcmp(a, "--json") && i + 1 < argc)
			json_out = argv[++i];
		else if (!strcmp(a, "--reference-pcm") && i + 1 < argc)
			ref_path = argv[++i];
		else if (!strcmp(a, "--write-pcm") && i + 1 < argc)
			pcm_out = argv[++i];
		else if (!strcmp(a, "--mode") && i + 1 < argc)
		{
			mode_name = argv[++i];
			if (!strcmp(mode_name, "unpaced"))
				mode = MODE_UNPACED;
			else if (!strcmp(mode_name, "paced"))
				mode = MODE_PACED;
			else if (!strcmp(mode_name, "seek"))
				mode = MODE_SEEK;
			else if (!strcmp(mode_name, "network-startup"))
				mode = MODE_NET_STARTUP;
			else if (!strcmp(mode_name, "network-stall"))
				mode = MODE_NET_STALL;
			else
				g_error("Unknown mode: %s", mode_name);
		}
		else if (!strcmp(a, "--paced-ms") && i + 1 < argc)
			paced_ms = atoi(argv[++i]);
		else if (!strcmp(a, "--seek-sec") && i + 1 < argc)
			seek_sec = atoi(argv[++i]);
		else if (!strcmp(a, "--stall-ms") && i + 1 < argc)
			stall_ms = atoi(argv[++i]);
		else if (!strcmp(a, "--timeout-ms") && i + 1 < argc)
			timeout_ms = atoi(argv[++i]);
		else if (!strcmp(a, "--wait-end-ms") && i + 1 < argc)
			wait_end_ms = atoi(argv[++i]);
		else if (!strcmp(a, "--expected-rate") && i + 1 < argc)
			expected_rate = atoi(argv[++i]);
		else if (!strcmp(a, "--expected-channels") && i + 1 < argc)
			expected_channels = atoi(argv[++i]);
		else if (!strcmp(a, "--expected-ms") && i + 1 < argc)
			expected_ms = atoi(argv[++i]);
		else if (!strcmp(a, "--duration-tolerance-ms") && i + 1 < argc)
			duration_tol_ms = atoi(argv[++i]);
		else if (!strcmp(a, "--require-exact"))
			require_exact = 1;
		else
			g_error("Unknown argument: %s", a);
	}
	if (!module || !file)
		g_error("usage: bench-input --module PATH --file PATH [options]");
	if (ref_path && !g_file_get_contents(ref_path, &ref_data, &ref_len, NULL))
		g_error("Cannot read reference PCM: %s", ref_path);

	g_mutex_init(&run.lock);
	g_cond_init(&run.cond);
	run.sink_capacity = 65536;
	run.seek_first_data = NULL;
	plugin = input_harness_open(module, &capture);
	input_harness_set_check_vis(&capture, FALSE);
	plugin->set_info_text = bench_info_text;
	install_output(plugin, &capture, mode);

	gint64 claim_start = g_get_monotonic_time();
	claimed = plugin->is_our_file ? plugin->is_our_file((char *) file) : FALSE;
	claim_ms = elapsed_ms(claim_start);

	if (eq.enabled && eq.before_play)
		bench_eq_apply(plugin, module, &eq);
	play_start = g_get_monotonic_time();
	plugin->play_file((char *) file);
	play_call_ms = elapsed_ms(play_start);
	if (eq.enabled && !bench_eq_apply(plugin, module, &eq))
	{
		error = g_strdup("Equalizer interface unavailable");
		status_ok = 0;
	}

	if (mode == MODE_NET_STARTUP || mode == MODE_NET_STALL)
	{
		if (mode == MODE_NET_STARTUP)
		{
			gint64 deadline = g_get_monotonic_time() +
				(gint64) timeout_ms * 1000;
			while (!wait_flag(&run.first_seen, 0) &&
			       g_get_monotonic_time() < deadline)
			{
				if (plugin->get_time)
					plugin->get_time();
				g_usleep(1000);
			}
			first_ok = wait_flag(&run.first_seen, 0);
		}
		else
			g_usleep((gulong) stall_ms * 1000);
		if (!first_ok)
		{
			error = g_strdup_printf(
				"Timed out after %d ms waiting for first PCM",
				timeout_ms);
			status_ok = 0;
		}
	}
	else if (mode == MODE_PACED)
	{
		first_ok = wait_flag(&run.first_seen, timeout_ms);
		if (!first_ok)
		{
			error = g_strdup_printf(
				"Timed out after %d ms waiting for first PCM",
				timeout_ms);
			status_ok = 0;
		}
		else
		{
			paced_deadline = g_get_monotonic_time() +
				(gint64) paced_ms * 1000;
			while (g_get_monotonic_time() < paced_deadline && status_ok)
				g_usleep(1000);
		}
	}
	else if (mode == MODE_SEEK)
	{
		first_ok = wait_flag(&run.first_seen, timeout_ms);
		if (!first_ok)
		{
			error = g_strdup_printf(
				"Timed out after %d ms waiting for first PCM",
				timeout_ms);
			status_ok = 0;
		}
		else
		{
			g_mutex_lock(&run.lock);
			run.seek_target_ms = seek_sec * 1000;
			run.seek_requested = TRUE;
			run.seek_start = g_get_monotonic_time();
			seek_start = run.seek_start;
			g_cond_broadcast(&run.cond);
			g_mutex_unlock(&run.lock);
			gint64 seek_call_start = g_get_monotonic_time();
			if (plugin->seek)
				plugin->seek(seek_sec);
			seek_call_ms = elapsed_ms(seek_call_start);
			seek_ok = wait_flag(&run.seek_first_seen, timeout_ms);
			if (!seek_ok)
			{
				error = g_strdup(
					"Timed out waiting for PCM after seek");
				status_ok = 0;
			}
		}
	}
	else
	{
		first_ok = wait_flag(&run.first_seen, timeout_ms);
		if (!first_ok)
		{
			error = g_strdup("No PCM written");
			status_ok = 0;
		}
		else
		{
			gint64 deadline = g_get_monotonic_time() +
				(gint64) wait_end_ms * 1000;
			while ((eof_status = plugin->get_time()) >= 0)
			{
				if (g_get_monotonic_time() >= deadline)
				{
					error = g_strdup_printf(
						"Timed out waiting for EOF at %d ms",
						eof_status);
					status_ok = 0;
					break;
				}
				g_usleep(1000);
			}
			eof_end = g_get_monotonic_time();
		}
	}

	g_mutex_lock(&run.lock);
	run.stopping = TRUE;
	g_cond_broadcast(&run.cond);
	g_mutex_unlock(&run.lock);
	bench_eq_finish(plugin, module, &eq);
	stop_start = g_get_monotonic_time();
	if (plugin->stop)
		plugin->stop();
	stop_end = g_get_monotonic_time();
	stop_ms = (stop_end - stop_start) / 1000.0;
	if (mode == MODE_UNPACED && eof_status != -1 && status_ok)
	{
		error = g_strdup_printf("Playback ended with status %d", eof_status);
		status_ok = 0;
	}

	g_mutex_lock(&run.lock);
	first_pcm_at = run.first_pcm;
	seek_first = run.seek_first;
	seek_ok = run.seek_first_seen;
	seek_position = run.seek_position_ms;
	seek_data = run.seek_first_data;
	run.seek_first_data = NULL;
	g_mutex_unlock(&run.lock);
	if (first_pcm_at)
		first_pcm_ms = (first_pcm_at - play_start) / 1000.0;
	if (eof_end)
		eof_ms = (eof_end - play_start) / 1000.0;
	if (seek_first)
		seek_first_ms = (seek_first - seek_start) / 1000.0;
	total_ms = elapsed_ms(play_start);

	if (pcm_out && capture.pcm && capture.pcm->len > 0)
	{
		GError *gerr = NULL;
		if (!g_file_set_contents(pcm_out, (gchar *) capture.pcm->data,
					 capture.pcm->len, &gerr))
		{
			error = g_strdup_printf("Cannot write PCM: %s",
						gerr->message);
			g_clear_error(&gerr);
			status_ok = 0;
		}
	}
	BenchReport report = {
		.module = module, .file = file, .mode = mode_name,
		.description = plugin->description ? plugin->description : "",
		.title = capture.title, .error = error, .json_path = json_out,
		.capture = &capture, .ref_data = (const guchar *) ref_data,
		.ref_len = ref_len, .seek_data = seek_data,
		.eq_interface = eq.interface, .eq_curve = eq.curve,
		.eq_units = eq.units, .eq_preamp = eq.preamp,
		.eq_bands = eq.bands, .eq_band_hz = eq.band_hz,
		.eq_enabled = eq.enabled, .eq_band_hz_valid = eq.band_hz_valid,
		.processing_enabled = eq.enabled, .eq_applied = eq.applied,
		.claimed = claimed, .ok = status_ok, .seek_first_pcm_seen = seek_ok,
		.require_exact = require_exact, .expected_rate = expected_rate,
		.expected_channels = expected_channels, .expected_ms = expected_ms,
		.duration_tolerance_ms = duration_tol_ms, .claim_ms = claim_ms,
		.play_call_ms = play_call_ms, .first_pcm_ms = first_pcm_ms,
		.eof_ms = eof_ms, .stop_ms = stop_ms, .total_ms = total_ms,
		.seek_target_ms = (gint64) seek_sec * 1000,
		.seek_call_ms = seek_call_ms,
		.seek_to_first_pcm_ms = seek_first_ms,
		.seek_position_ms = seek_position,
	};
	gboolean report_ok = bench_report_write(&report);
	if (seek_data)
		g_byte_array_unref(seek_data);
	g_free(error);
	g_free(ref_data);
	input_harness_close();
	g_mutex_clear(&run.lock);
	g_cond_clear(&run.cond);
	return status_ok && report_ok ? 0 : 2;
}
