#ifndef XMMS_BENCH_INPUT_REPORT_H
#define XMMS_BENCH_INPUT_REPORT_H

#include <glib.h>
#include "input-harness.h"

typedef struct
{
	const char *module, *file, *mode, *description, *title, *error;
	const char *json_path;
	const InputCapture *capture;
	const guchar *ref_data;
	gsize ref_len;
	const GByteArray *seek_data;
	const char *eq_interface, *eq_curve, *eq_units;
	double eq_preamp;
	const double *eq_bands, *eq_band_hz;
	gboolean eq_enabled, eq_band_hz_valid;
	gboolean processing_enabled, eq_applied, claimed, ok;
	gboolean seek_first_pcm_seen, require_exact;
	int expected_rate, expected_channels, expected_ms, duration_tolerance_ms;
	double claim_ms, play_call_ms, first_pcm_ms, eof_ms, stop_ms;
	double total_ms, seek_call_ms, seek_to_first_pcm_ms;
	gint64 seek_target_ms, seek_position_ms;
} BenchReport;

gboolean bench_report_write(const BenchReport *report);

#endif
