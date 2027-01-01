#include <dlfcn.h>
#include <unistd.h>
#include "input-harness.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"
#include "xmms/util_dialog.h"
#include "xmms/widget.h"

static void *module;
static InputPlugin *plugin;
static InputCapture *audio;
static gchar *title_format;
static gint position;
static guint offset;

static void capture_info(char *title, int length, int bitrate, int rate,
			 int channels);

__attribute__((weak)) gboolean util_dialog_keypress_cb(GtkWidget *w,
		WidgetEvent *event, gpointer data)
{ (void) w; (void) event; (void) data; return FALSE; }

__attribute__((weak)) void widget_connect_key(GtkWidget *widget,
		WidgetEventReturnCb cb, gpointer data)
{ (void) widget; (void) cb; (void) data; }

/*
 * Plugin tests that do not link the player core resolve the playback
 * identity entry points from the host binary; binaries with the real core
 * keep their own strong definitions.
 */
__attribute__((weak)) PlaybackIdentity playlist_notify_playback_identity(void)
{
	return (PlaybackIdentity){ 0, 0 };
}

__attribute__((weak)) void playlist_set_info_identity(PlaybackIdentity identity,
						      char *title, int length,
						      int rate, int freq,
						      int nch)
{
	(void) identity;
	if (audio)
		capture_info(title, length, rate, freq, nch);
}

__attribute__((weak)) void playlist_notify_info_text_set_identity(
	PlaybackIdentity identity, const gchar *text)
{
	(void) identity;
	(void) text;
}

gchar *xmms_get_gentitle_format(void)
{
	return title_format ? title_format : "%p - %t";
}

void input_harness_set_format(gchar *format)
{
	title_format = format;
}

static int open_audio(AFormat format, int rate, int channels)
{
	audio->opens++;
	audio->opened_on_caller = g_thread_self() == audio->caller;
	audio->format = format;
	audio->rate = rate;
	audio->channels = channels;
	g_atomic_int_set(&audio->polls, 0);
	g_atomic_int_set(&audio->writes, 0);
	g_atomic_int_set(&audio->playing_calls, 0);
	g_atomic_int_set((gint *)&audio->flushes, 0);
	g_atomic_int_set(&audio->draining, FALSE);
	g_atomic_int_set((gint *)&audio->paused, FALSE);
	g_assert_cmpint(rate, >, 0);
	g_assert_cmpint(channels, >, 0);
	g_assert_true(format == FMT_S16_NE || format == FMT_S16_LE);
	return !audio->fail_open;
}

static int written_time(void)
{
	int fixed = g_atomic_int_get(&audio->fixed_written_ms);

	return fixed >= 0 ? fixed : g_atomic_int_get(&position);
}

static int output_time(void)
{
	int fixed = g_atomic_int_get(&audio->fixed_output_ms);
	if (g_atomic_int_get(&audio->output_failed)) return -2;
	if (g_atomic_int_get(&audio->drain_clock))
		return g_atomic_int_get(&audio->drain_time_ms);
	if (fixed >= 0)
		return fixed;
	int time = g_atomic_int_get(&position);
	int lag = g_atomic_int_get(&audio->clock_lag_ms);
	if (lag > 0 && g_atomic_int_get(&audio->draining))
		time = MAX(time - lag, 0);
	return time;
}

static void write_audio(void *data, int size)
{
	gint capacity = g_atomic_int_get(&audio->capacity);
	gint paused = g_atomic_int_get((gint *)&audio->paused);
	gint check_vis = g_atomic_int_get(&audio->check_vis);

	g_assert_cmpint(size, >, 0);
	g_assert_cmpint(size, <=, capacity);
	g_assert_false(paused);
	g_assert_cmpint(size % (2 * audio->channels), ==, 0);
	if (check_vis)
	{
		g_assert_cmpuint(audio->vis->len, ==, audio->pcm->len + size);
		g_assert_cmpint(audio->vis_time, ==, written_time());
	}
	g_byte_array_append(audio->pcm, data, size);
	gint64 bytes = audio->pcm->len - offset;
	g_atomic_int_set(&position, g_atomic_int_get(&audio->flush_time) +
			 bytes * 1000 / (2 * audio->channels * audio->rate));
	g_atomic_int_inc(&audio->writes);
}

static void flush(int time)
{
	g_atomic_int_set(&audio->flush_time, time);
	offset = audio->pcm->len;
	g_atomic_int_set(&position, time);
	g_atomic_int_set(&audio->draining, FALSE);
	g_atomic_int_inc(&audio->flushes);
}

static void close_audio(void)
{
	audio->closes++;
}

static void output_pause(short paused)
{
	g_atomic_int_set((gint *)&audio->paused, paused);
}

static void output_get_volume(int *l, int *r)
{
	*l = audio->volume_l;
	*r = audio->volume_r;
}

static void output_set_volume(int l, int r)
{
	audio->volume_l = l;
	audio->volume_r = r;
	g_atomic_int_inc(&audio->volume_sets);
}

static int buffer_free(void)
{
	g_atomic_int_inc(&audio->polls);
	return g_atomic_int_get(&audio->capacity);
}

static int buffer_playing(void)
{
	g_atomic_int_inc(&audio->playing_calls);
	if (g_atomic_int_get(&audio->output_failed)) return FALSE;
	if (g_atomic_int_get(&audio->drain_clock))
	{
		gint written = written_time();
		gint time = g_atomic_int_get(&audio->drain_time_ms);

		if (time < written)
		{
			time = MIN(time +
				   g_atomic_int_get(&audio->drain_step_ms),
				   written);
			g_atomic_int_set(&audio->drain_time_ms, time);
		}
		return time < written;
	}
	g_atomic_int_set(&audio->draining, TRUE);
	return g_atomic_int_get(&audio->busy);
}

static OutputPlugin output = {
	.get_volume = output_get_volume,
	.set_volume = output_set_volume,
	.open_audio = open_audio,
	.write_audio = write_audio,
	.close_audio = close_audio,
	.flush = flush,
	.pause = output_pause,
	.buffer_free = buffer_free,
	.buffer_playing = buffer_playing,
	.written_time = written_time,
	.output_time = output_time,
};

static void capture_info(char *title, int length, int bitrate, int rate, int channels)
{
	audio->info_calls++;
	audio->informed_on_caller = g_thread_self() == audio->caller;
	g_free(audio->title);
	audio->title = g_strdup(title);
	audio->length = length;
	audio->bitrate = bitrate;
	audio->frequency = rate;
	audio->info_channels = channels;
}

static void capture_vis(int time, AFormat format, int channels, int size, void *data)
{
	g_assert_cmpint(format, ==, audio->format);
	g_assert_cmpint(channels, ==, audio->channels);
	g_assert_cmpint(size, >, 0);
	audio->vis_time = time;
	g_byte_array_append(audio->vis, data, size);
}

static InputPlugin *load_plugin(const char *path, InputCapture *capture,
				gboolean host)
{
	InputPlugin *(*get_info)(void);

	g_assert_null(module);
	if (!g_path_is_absolute(path))
		g_error("Expected an absolute module path: %s", path);
	alarm(15);
	module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	if (!module)
		g_error("Cannot load %s: %s", path, dlerror());
	get_info = dlsym(module, "get_iplugin_info");
	if (!get_info)
		g_error("%s: %s", path, dlerror());
	plugin = get_info();
	g_assert_nonnull(plugin);
	audio = capture;
	*audio = (InputCapture) {
		.caller = g_thread_self(),
		.pcm = g_byte_array_new(),
		.vis = g_byte_array_new(),
		.capacity = 65536,
		.fixed_output_ms = -1,
		.fixed_written_ms = -1,
		.check_vis = TRUE,
		.drain_time_ms = 0,
	};
	flush(0);
	/* Plugins resolve the identity entry points from the host binary;
	 * keep them referenced so section GC cannot drop them. */
	PlaybackIdentity (* volatile keep_capture)(void) =
		playlist_notify_playback_identity;
	void (* volatile keep_set_info)(PlaybackIdentity, char *, int, int,
					int, int) = playlist_set_info_identity;
	void (* volatile keep_status)(PlaybackIdentity, const gchar *) =
		playlist_notify_info_text_set_identity;

	(void) keep_capture;
	(void) keep_set_info;
	(void) keep_status;
	if (!host)
	{
		plugin->output = &output;
		plugin->set_info = capture_info;
		plugin->add_vis_pcm = capture_vis;
	}
	if (plugin->init)
		plugin->init();
	return plugin;
}

InputPlugin *input_harness_open(const char *path, InputCapture *capture)
{
	return load_plugin(path, capture, FALSE);
}

InputPlugin *input_harness_open_host(const char *path, InputCapture *capture)
{
	return load_plugin(path, capture, TRUE);
}

OutputPlugin *input_harness_output_plugin(void)
{
	return &output;
}

int input_harness_wait_end(void)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	int time;

	while ((time = plugin->get_time()) >= 0)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("Playback timed out at %d ms", time);
		g_usleep(1000);
	}
	return time;
}

void input_harness_set_capacity(InputCapture *capture, int bytes)
{
	g_assert_cmpint(bytes, >=, 0);
	g_atomic_int_set(&capture->capacity, bytes);
}

void input_harness_set_busy(InputCapture *capture, gboolean busy)
{
	g_atomic_int_set(&capture->busy, busy);
}

void input_harness_set_lag(InputCapture *capture, int ms)
{
	g_assert_cmpint(ms, >=, 0);
	g_atomic_int_set(&capture->clock_lag_ms, ms);
}

void input_harness_set_output_clock(InputCapture *capture, int ms)
{
	g_atomic_int_set(&capture->fixed_output_ms, ms);
}

void input_harness_set_written_clock(InputCapture *capture, int ms)
{
	g_atomic_int_set(&capture->fixed_written_ms, ms);
}

void input_harness_set_check_vis(InputCapture *capture, gboolean check)
{
	g_atomic_int_set(&capture->check_vis, check);
}

void input_harness_start_drain_clock(InputCapture *capture,
				     int capacity_bytes, int step_ms)
{
	g_atomic_int_set(&capture->capacity, capacity_bytes);
	g_atomic_int_set(&capture->polls, 0);
	g_atomic_int_set(&capture->flushes, 0);
	g_atomic_int_set(&capture->draining, FALSE);
	g_atomic_int_set(&capture->drain_clock, TRUE);
	g_atomic_int_set(&capture->drain_step_ms, step_ms > 0 ? step_ms : 1);
	g_atomic_int_set(&capture->drain_time_ms, 0);
}

void input_harness_wait_for(gint *value, int target, const char *event)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_atomic_int_get(value) < target)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for %s", event);
		g_usleep(1000);
	}
}

void input_harness_wait_flush(InputCapture *capture, int time,
			      const char *event)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_atomic_int_get(&capture->flushes) < 1 ||
	       g_atomic_int_get(&capture->flush_time) != time)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for %s", event);
		g_usleep(1000);
	}
}

void input_harness_close(void)
{
	if (plugin->cleanup)
		plugin->cleanup();
	if (dlclose(module) != 0)
		g_error("Cannot unload input plugin: %s", dlerror());
	module = NULL;
	plugin = NULL;
	g_free(audio->title);
	g_byte_array_unref(audio->pcm);
	g_byte_array_unref(audio->vis);
	audio = NULL;
	alarm(0);
}

static GtkWidget *find_widget(GtkWidget *root, const char *name)
{
	GtkWidget *child, *found;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_widget(child, name);
		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_file_info(void)
{
	GList *windows = gtk_window_list_toplevels();
	GList *node;
	GtkWidget *dialog = NULL;

	for (node = windows; node; node = node->next)
	{
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)),
			      "file-info") == 0)
		{
			dialog = GTK_WIDGET(node->data);
			break;
		}
	}
	g_list_free(windows);
	return dialog;
}

void input_harness_wait_file_info(GtkWidget *dialog)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	g_assert_nonnull(dialog);
	while (g_object_get_data(G_OBJECT(dialog), "file-info-busy") &&
	       g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	gpointer busy = g_object_get_data(G_OBJECT(dialog),
					  "file-info-busy");
	g_assert_null(busy);
}

/* File Info runs on the thread that invokes the plugin callback, so tests
 * call these on the thread that ran gtk_init(). The dialog stays alive until
 * input_harness_close_file_info(). */
GtkWidget *input_harness_file_info(const char *path)
{
	g_assert_nonnull(plugin);
	g_assert_nonnull(plugin->file_info_box);
	plugin->file_info_box((char *)path);
	GtkWidget *dialog = find_file_info();

	g_assert_nonnull(dialog);
	input_harness_wait_file_info(dialog);
	return dialog;
}

const gchar *input_harness_info_field(GtkWidget *dialog, const char *field)
{
	g_autofree gchar *name = g_strdup_printf("file-info-%s", field);
	GtkWidget *value = find_widget(dialog, name);

	g_assert_nonnull(value);
	g_assert_true(GTK_IS_LABEL(value));
	return gtk_label_get_text(GTK_LABEL(value));
}

static gboolean inspect_dialog(GtkWidget *widget, int *buttons)
{
	GtkWidget *child;

	if (GTK_IS_EDITABLE(widget) || GTK_IS_TEXT(widget) ||
	    GTK_IS_CHECK_BUTTON(widget) || GTK_IS_SWITCH(widget) ||
	    GTK_IS_DROP_DOWN(widget) || GTK_IS_SCALE(widget))
		return FALSE;
	if (GTK_IS_BUTTON(widget))
	{
		(*buttons)++;
		if (g_strcmp0(gtk_widget_get_name(widget),
			      "file-info-close") != 0)
			return FALSE;
	}
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		if (!inspect_dialog(child, buttons))
			return FALSE;
	}
	return TRUE;
}

gboolean input_harness_info_readonly(GtkWidget *dialog)
{
	int buttons = 0;

	return inspect_dialog(dialog, &buttons) && buttons == 1;
}

void input_harness_close_file_info(GtkWidget *dialog)
{
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(find_file_info());
}
