#include <glib.h>
#include <glib/gstdio.h>
#include <dlfcn.h>
#include <string.h>

#include "../xmms/plugin.h"

gint ctrlsocket_get_session_id(void)
{
	return -1;
}

gboolean effects_enabled(void)
{
	return FALSE;
}

EffectPlugin *get_current_effect_plugin(void)
{
	return NULL;
}

#define RATE 44100
#define CHANNELS 2
#define DURATION_MS 8000
#define CHUNK_BYTES 8192
#define BYTES_PER_MS (RATE * CHANNELS * 2 / 1000)
#define TOTAL_BYTES (BYTES_PER_MS * DURATION_MS)
#define MIN_PACING_MS 3000
#define CLOCK_SLACK_MS 500
#define HARD_CAP_MS 60000
#define MIN_FINAL_OUTPUT_TIME_MS (DURATION_MS / 4)
#define CONTROL_CLOCK_RATE 8

static gchar *plugin_path;
static gchar *sandbox_dir;

static gint64 control_opened_at_usec;
static glong control_written_bytes;

static int control_open(AFormat fmt, int rate, int nch)
{
	(void) fmt;
	(void) rate;
	(void) nch;
	control_opened_at_usec = g_get_monotonic_time();
	control_written_bytes = 0;
	return 1;
}

static void control_write(void *ptr, int length)
{
	(void) ptr;
	control_written_bytes += length;
}

static void control_close(void)
{
	control_written_bytes = 0;
}

static void control_flush(int time) { (void) time; }
static void control_pause(short paused) { (void) paused; }

static int control_free(void)
{
	gint64 elapsed_ms =
		(g_get_monotonic_time() - control_opened_at_usec) / 1000;
	gint64 drained = elapsed_ms * BYTES_PER_MS;

	return (int) CLAMP(65536 - (control_written_bytes - drained),
			   0, 65536);
}

static int control_playing(void) { return control_written_bytes > 0; }

static int control_output_time(void)
{
	return (int) ((g_get_monotonic_time() - control_opened_at_usec) / 1000)
		* CONTROL_CLOCK_RATE;
}

static int control_written_time(void)
{
	return (int) (control_written_bytes / BYTES_PER_MS);
}

static OutputPlugin control_plugin = {
	.description = "failing control: clock runs ahead",
	.open_audio = control_open,
	.write_audio = control_write,
	.close_audio = control_close,
	.flush = control_flush,
	.pause = control_pause,
	.buffer_free = control_free,
	.buffer_playing = control_playing,
	.output_time = control_output_time,
	.written_time = control_written_time,
};

/* Writes DURATION_MS worth of audio through op, enforcing the wall
 * cap, clock bound and back-pressure. Returns NULL when op paced
 * within every bound, or a malloc'd description of the violation. */
static gchar *run_pacing_probe(OutputPlugin *op)
{
	GTimer *timer;
	guint8 chunk[CHUNK_BYTES];
	gchar *violation = NULL;
	glong written = 0;
	gint output_time;
	gdouble elapsed_ms;

	timer = g_timer_new();
	memset(chunk, 0, sizeof (chunk));
	while (written < TOTAL_BYTES && violation == NULL)
	{
		elapsed_ms = g_timer_elapsed(timer, NULL) * 1000;
		if (elapsed_ms > HARD_CAP_MS)
		{
			violation = g_strdup_printf(
				"%.0f ms of wall time with unwritten audio;"
				" back-pressure is stuck", elapsed_ms);
			break;
		}

		output_time = op->output_time();
		if (output_time > (gint) elapsed_ms + CLOCK_SLACK_MS)
		{
			violation = g_strdup_printf(
				"clock ran ahead: output_time %d ms after"
				" %.0f ms wall", output_time, elapsed_ms);
			break;
		}

		if (op->buffer_free() >= (gint) sizeof (chunk))
		{
			op->write_audio(chunk, sizeof (chunk));
			written += sizeof (chunk);
		}
		else
			g_usleep(1000);
	}
	if (violation == NULL)
	{
		elapsed_ms = g_timer_elapsed(timer, NULL) * 1000;
		output_time = op->output_time();
		if (elapsed_ms < MIN_PACING_MS)
			violation = g_strdup_printf(
				"not paced: %.0f ms wall for %d ms audio",
				elapsed_ms, DURATION_MS);
		else if (output_time < MIN_FINAL_OUTPUT_TIME_MS)
			violation = g_strdup_printf(
				"final output_time %d ms below %d",
				output_time, MIN_FINAL_OUTPUT_TIME_MS);
		else
			g_test_message("final: %.0f ms wall clock for %d ms"
				       " of audio, output_time %d ms",
				       elapsed_ms, DURATION_MS, output_time);
	}
	g_timer_destroy(timer);

	return violation;
}

static void test_output_plugin_paces_playback(void)
{
	gpointer handle;
	OutputPlugin *(*get_oplugin_info) (void);
	OutputPlugin *op;
	gchar *violation;
	gint open_rc;

	handle = dlopen(plugin_path, RTLD_NOW | RTLD_GLOBAL);
	if (handle == NULL)
		g_error("dlopen(%s) failed: %s", plugin_path, dlerror());

	get_oplugin_info = (OutputPlugin * (*)(void)) dlsym(handle,
							   "get_oplugin_info");
	if (get_oplugin_info == NULL)
		g_error("dlsym(get_oplugin_info) failed: %s", dlerror());
	op = get_oplugin_info();
	if (op == NULL)
		g_error("get_oplugin_info() returned NULL");
	g_test_message("plugin under test: %s", op->description);

	if (op->init)
		op->init();

	open_rc = op->open_audio(FMT_S16_NE, RATE, CHANNELS);
	if (open_rc == 0)
		g_error("%s: open_audio failed; the required pacing case"
			" must fail, not skip", op->description);

	violation = run_pacing_probe(op);
	op->close_audio();
	dlclose(handle);
	if (violation != NULL)
		g_error("%s: %s", op->description, violation);
	g_free(violation);
}

static void test_failing_control_violates_clock(void)
{
	gchar *violation;

	if (control_plugin.open_audio(FMT_S16_NE, RATE, CHANNELS) == 0)
		g_error("failing control could not open its simulated"
			" device");
	violation = run_pacing_probe(&control_plugin);
	control_plugin.close_audio();
	if (violation == NULL)
		g_error("failing control passed; the pacing bounds no"
			" longer detect a clock violation");
	g_test_message("control rejected as expected: %s", violation);
	g_assert_nonnull(strstr(violation, "clock ran ahead"));
	g_free(violation);
}

int main(int argc, char **argv)
{
	gchar *sandbox;

	sandbox = g_dir_make_tmp("xmms-test-output-pacing-XXXXXX", NULL);
	g_assert_nonnull(sandbox);
	g_setenv("HOME", sandbox, TRUE);
	sandbox_dir = sandbox;

	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal((GLogLevelFlags) G_LOG_FATAL_MASK);

	if (argc < 2)
		g_error("usage: %s /path/to/output-plugin.so", argv[0]);
	plugin_path = argv[1];

	g_test_add_func("/output-pacing/plugin-paces-playback",
			test_output_plugin_paces_playback);
	g_test_add_func("/output-pacing/failing-control-violates-clock",
			test_failing_control_violates_clock);

	g_test_run();
	g_free(sandbox_dir);

	return 0;
}
