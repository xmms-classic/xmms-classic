#include <glib.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio_analysis.h"
#include "vis_frame.h"

#define FRAME_COUNT 480u
#define SAMPLE_STRIDE 32u

static guint32 rng_state;

static guint32 next_random(void)
{
	rng_state = rng_state * 1664525u + 1013904223u;
	return rng_state;
}

static gint32 triangle(guint phase)
{
	guint position = phase & 511u;

	if (position < 256u)
		return (gint32)position * 128 - 32768;
	return 32767 - (gint32)(position - 256u) * 128;
}

static void fill_pcm(gint16 source[2][VIS_FRAME_PCM_SAMPLES], guint frame)
{
	guint i;
	guint low_step = 2u + ((frame / 32u) % 5u);
	guint high_step = 13u + ((frame / 16u) % 7u);
	gboolean burst = (frame % 90u) < 45u;
	gint32 amplitude = burst ? 19000 : 4500;
	guint low_phase = (frame * 17u) & 511u;
	guint high_phase = (frame * 41u) & 511u;

	rng_state = 0x9e3779b9u ^ frame;
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++) {
		gint32 left;
		gint32 right;
		gint32 noise;

		low_phase = (low_phase + low_step) & 511u;
		high_phase = (high_phase + high_step) & 511u;
		left = (triangle(low_phase) * amplitude) >> 15;
		right = (triangle(high_phase) * (amplitude / 2)) >> 15;
		noise = (gint32)(next_random() >> 22) - 512;
		left += noise;
		right += noise / 2;
		if (left > 32767)
			left = 32767;
		if (left < -32768)
			left = -32768;
		if (right > 32767)
			right = 32767;
		if (right < -32768)
			right = -32768;
		source[0][i] = (gint16)left;
		source[1][i] = (gint16)right;
	}
}

static void analysis_step(ChristmasAudioAnalysis *analysis,
			  gint16 source[2][VIS_FRAME_PCM_SAMPLES], guint frame,
			  gint16 freq_out[2][VIS_FRAME_FREQ_BINS])
{
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];

	fill_pcm(source, frame);
	vis_frame_capture(source, 2);
	vis_frame_compute(FALSE, 0, TRUE, 2, pcm, freq_out);
	christmas_audio_analysis_update(analysis,
					freq_out[frame % 2u],
					CHRISTMAS_AUDIO_BINS, TRUE,
					1.0 / 60.0);
}

static guint64 hash_bytes(guint64 hash, const void *data, gsize size)
{
	const unsigned char *bytes = data;
	gsize i;

	for (i = 0; i < size; i++) {
		hash ^= bytes[i];
		hash *= 1099511628211ULL;
	}
	return hash;
}

static float frame_values(const ChristmasAudioAnalysis *analysis,
			  guint index)
{
	switch (index) {
		case 0:
			return analysis->bass;
		case 1:
			return analysis->mid;
		case 2:
			return analysis->treble;
		case 3:
			return analysis->onset;
		case 4:
			return analysis->beat;
		case 5:
			return analysis->energy;
		case 6:
			return analysis->star_pulse;
		case 7:
			return analysis->light_twinkle;
		case 8:
			return analysis->beat_surge;
		case 9:
			return analysis->idle_mix;
		case 10:
			return (gfloat)analysis->time;
		case 11:
			return (gfloat)analysis->beat_count;
		default:
			return analysis->meters[index - 12u];
	}
}

static gboolean values_finite(const ChristmasAudioAnalysis *analysis)
{
	guint i;

	if (!isfinite(analysis->bass) || !isfinite(analysis->mid) ||
	    !isfinite(analysis->treble) || !isfinite(analysis->onset) ||
	    !isfinite(analysis->beat) || !isfinite(analysis->energy) ||
	    !isfinite(analysis->star_pulse) ||
	    !isfinite(analysis->light_twinkle) ||
	    !isfinite(analysis->beat_surge) ||
	    !isfinite(analysis->idle_mix) || !isfinite(analysis->time))
		return FALSE;
	for (i = 0; i < CHRISTMAS_METER_BANDS; i++)
		if (!isfinite(analysis->meters[i]))
			return FALSE;
	return TRUE;
}

static gboolean run_reference(guint64 *hash_out, gint *beat_count_out)
{
	ChristmasAudioAnalysis analysis;
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	guint64 hash = 1469598103934665603ULL;
	guint frame;

	christmas_audio_analysis_init(&analysis);
	for (frame = 0; frame < FRAME_COUNT; frame++) {
		analysis_step(&analysis, source, frame, freq);
		if (!values_finite(&analysis))
			return FALSE;
		hash = hash_bytes(hash, &analysis, sizeof(analysis));
		if (frame % SAMPLE_STRIDE == 0) {
			guint index;

			for (index = 0; index <= 10u + CHRISTMAS_METER_BANDS;
			     index++) {
				gfloat value = frame_values(&analysis, index);

				printf("value %u %u %.9g\n",
				       frame / SAMPLE_STRIDE, index, value);
			}
		}
	}
	printf("frames %u\n", FRAME_COUNT);
	printf("hash %016llx\n", (unsigned long long)hash);
	printf("beat_count %u\n", analysis.beat_count);
	printf("idle %d\n", analysis.idle ? 1 : 0);
	*hash_out = hash;
	*beat_count_out = (gint)analysis.beat_count;
	return TRUE;
}

static guint64 run_benchmark(guint iterations)
{
	ChristmasAudioAnalysis analysis;
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	guint64 best_us = G_MAXUINT64;
	guint iteration;
	volatile gfloat sink = 0.0f;

	for (iteration = 0; iteration <= iterations; iteration++) {
		guint frame;
		gint64 start = g_get_monotonic_time();

		christmas_audio_analysis_init(&analysis);
		for (frame = 0; frame < FRAME_COUNT; frame++)
			analysis_step(&analysis, source, frame, freq);
		sink += analysis.energy + analysis.beat + analysis.bass +
			analysis.meters[0];
		if (iteration > 0) {
			guint64 elapsed = (guint64)(g_get_monotonic_time() - start);

			if (elapsed < best_us)
				best_us = elapsed;
		}
	}
	printf("benchmark_min_us %llu\n", (unsigned long long)best_us);
	printf("benchmark_frames %u\n", FRAME_COUNT);
	printf("benchmark_iterations %u\n", iterations);
	printf("sink %.9g\n", sink);
	return best_us;
}

int main(int argc, char **argv)
{
	guint iterations = 3;
	guint64 hash;
	gint beat_count;
	int index;

	for (index = 1; index < argc; index++) {
		if (strcmp(argv[index], "--benchmark-iterations") == 0 &&
		    index + 1 < argc) {
			long value = strtol(argv[++index], NULL, 10);

			if (value < 0 || value > 1000) {
				g_printerr(
					"fixture-audio-flags: invalid iteration count\n");
				return 2;
			}
			iterations = (guint)value;
		} else {
			g_printerr(
				"usage: fixture-audio-flags [--benchmark-iterations N]\n");
			return 2;
		}
	}
	if (!run_reference(&hash, &beat_count)) {
		g_printerr("fixture-audio-flags: non-finite audio analysis\n");
		return 1;
	}
	if (beat_count <= 0) {
		g_printerr("fixture-audio-flags: no beat onset detected\n");
		return 1;
	}
	run_benchmark(iterations);
	return 0;
}
