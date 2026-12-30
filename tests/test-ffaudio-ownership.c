#include <glib/gstdio.h>
#include <locale.h>
#include <string.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "xmms.h"
#include "libxmms/configfile.h"

Config cfg;
GList *disabled_iplugins;
GList *skinlist;
PlayStatus *mainwin_playstatus;
struct OutputPluginData *op_data;
struct EffectPluginData *ep_data;
struct GeneralPluginData *gp_data;
struct VisPluginData *vp_data;
extern struct InputPluginData *ip_data;

void output_get_volume(int *l, int *r)
{
	*l = 0;
	*r = 0;
}

void output_set_volume(int l, int r)
{
	(void) l;
	(void) r;
}

void vis_send_data(gint16 pcm_data[2][512], int nch, int length)
{
	(void) pcm_data;
	(void) nch;
	(void) length;
}

static int output_opens;
static gchar *info_title;
static int info_length;

static int out_open(AFormat format, int rate, int channels)
{
	(void) format;
	(void) rate;
	(void) channels;
	output_opens++;
	return TRUE;
}

static void out_write(void *ptr, int length)
{
	(void) ptr;
	(void) length;
}

static void out_close(void) {}
static void out_flush(int time) { (void) time; }
static void out_pause(short paused) { (void) paused; }
static int out_free(void) { return 65536; }
static int out_false(void) { return FALSE; }
static int out_zero(void) { return 0; }

static OutputPlugin output = {
	.open_audio = out_open,
	.write_audio = out_write,
	.close_audio = out_close,
	.flush = out_flush,
	.pause = out_pause,
	.buffer_free = out_free,
	.buffer_playing = out_false,
	.output_time = out_zero,
	.written_time = out_zero,
};

OutputPlugin *get_current_output_plugin(void)
{
	return &output;
}

OutputPlugin *get_active_output_plugin(void)
{
	return &output;
}

void output_activate_selected(void) {}
void output_report_init_failure(void) {}
gboolean output_init_failed(void) { return FALSE; }

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button,
			     gboolean modal, GCallback action, gpointer data)
{
	(void) title;
	(void) text;
	(void) button;
	(void) modal;
	(void) action;
	(void) data;
	return NULL;
}

void mainwin_stop_pushed(void) {}
void mainwin_set_info_text(void) {}
void mainwin_set_song_info(gint rate, gint freq, gint nch)
{
	(void) rate;
	(void) freq;
	(void) nch;
}
void playstatus_set_status(PlayStatus *status, PStatus value)
{
	(void) status;
	(void) value;
}
void scan_skins(void) {}
void load_skin(const gchar *path) { (void) path; }
void playlist_generate_shuffle_list(void) {}
void __playlist_generate_shuffle_list(void) {}
void playlist_request_info_scan(void) {}
void playlist_notify_init(pthread_t thread) { (void) thread; }
void playlist_notify_info_text_set(const gchar *text) { (void) text; }
void playlist_notify_info_text_discard(void) {}
void playlist_notify_playback_seek(void) {}
void playlist_notify_song_info_for(PlaylistNotifyToken token, int rate,
				   int freq, int channels)
{
	(void) token; (void) rate; (void) freq; (void) channels;
}
PlaylistNotifyToken playlist_notify_callback_token(void)
{
	return (PlaylistNotifyToken) { 0, 0 };
}
gboolean playlist_notify_token_current(PlaylistNotifyToken token)
{
	(void) token;
	return TRUE;
}
guint64 playlist_notify_playback_id(void) { return 0; }
void playlist_notify_playback_position(gint time_ms) { (void) time_ms; }
void playlist_notify_list(void) {}
void playlist_notify_position(void) {}
void playlist_notify_info_text(void) {}
void playlist_notify_song_info(int rate, int freq, int channels)
{
	(void) rate;
	(void) freq;
	(void) channels;
}
void playlist_notify_playback_start(void) {}
void playlist_notify_set_viewport(int first, int count)
{
	(void) first;
	(void) count;
}
void playlist_notify_get_viewport(int *first, int *count)
{
	*first = 0;
	*count = 0;
}
void playlist_notify_check_position(int pos) { (void) pos; }
void playlist_notify_clear(void) {}
void playlist_notify_playback_started(const char *filename)
{
	(void) filename;
}
void playlist_notify_playback_stopped(void) {}
void playlist_notify_playback_ended(void) {}

void playlist_set_info(gchar *title, gint length, gint rate, gint freq,
		       gint nch)
{
	(void) rate;
	(void) freq;
	(void) nch;
	g_free(info_title);
	info_title = g_strdup(title);
	info_length = length;
}

void general_enable_from_stringified_list(gchar *list) { (void) list; }
void vis_enable_from_stringified_list(gchar *list) { (void) list; }
void effect_enable_from_stringified_list(gchar *list) { (void) list; }
gint ctrlsocket_get_session_id(void) { return 0; }
void vis_disable_plugin(VisPlugin *plugin) { (void) plugin; }
GList *get_general_enabled_list(void) { return NULL; }
void enable_general_plugin(int i, gboolean enable)
{
	(void) i;
	(void) enable;
}
GList *get_vis_enabled_list(void) { return NULL; }
void enable_vis_plugin(int i, gboolean enable)
{
	(void) i;
	(void) enable;
}
gboolean util_dialog_keypress_cb(GtkWidget *w, WidgetEvent *event,
				 gpointer data)
{
	(void) w;
	(void) event;
	(void) data;
	return FALSE;
}
void widget_connect_key(GtkWidget *widget, WidgetEventReturnCb cb,
			gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

static GtkWidget *find_named(GtkWidget *root, const char *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_top_level(const char *name)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *window = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)), name) == 0)
		{
			window = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return window;
}

static GtkWidget *find_top_level_title(const char *prefix)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *window = NULL;

	for (GList *node = windows; node; node = node->next)
	{
		GtkWindow *candidate = GTK_WINDOW(node->data);

		if (gtk_window_get_title(candidate) &&
		    g_str_has_prefix(gtk_window_get_title(candidate), prefix))
		{
			window = GTK_WIDGET(node->data);
			break;
		}
	}
	g_list_free(windows);
	return window;
}

static InputPlugin *find_plugin(const char *basename)
{
	for (GList *node = get_input_list(); node; node = node->next)
	{
		InputPlugin *plugin = node->data;
		const gchar *slash = plugin->filename ?
			strrchr(plugin->filename, '/') : NULL;
		const gchar *name = slash ? slash + 1 : plugin->filename;

		if (g_strcmp0(name, basename) == 0)
			return plugin;
	}
	return NULL;
}

static gchar *copy_module(const gchar *source, const gchar *dir,
			  const gchar *name)
{
	gchar *dest = g_build_filename(dir, "Input", name, NULL);
	gchar *contents = NULL;
	gsize length = 0;
	gboolean read_ok = g_file_get_contents(source, &contents, &length, NULL);

	g_assert_true(read_ok);
	gboolean written = g_file_set_contents(dest, contents, length, NULL);

	g_assert_true(written);
	g_free(contents);
	return dest;
}

static void assert_playlist_owner(InputPlugin *expected, const char *path)
{
	g_free(info_title);
	info_title = NULL;
	output_opens = 0;
	input_play((char *) path);
	g_assert_true(get_current_input_plugin() == expected);
	input_stop();
}

static void assert_title_owner(const char *path, gboolean ffaudio)
{
	gchar *title = NULL;
	gint length = -1;

	input_get_song_info((char *) path, &title, &length);
	g_assert_nonnull(title);
	if (ffaudio)
	{
		g_assert_cmpstr(title, ==, "Trio - Rain");
		g_assert_cmpint(length, ==, 1000);
	}
	else
	{
		g_assert_cmpstr(title, !=, "Trio - Rain");
		g_assert_cmpint(length, ==, 1000);
	}
	g_free(title);
}

static void assert_file_info_owner(const char *path, gboolean ffaudio)
{
	input_file_info_box((char *) path);
	GtkWidget *shared = find_top_level("file-info");

	if (ffaudio)
	{
		g_assert_nonnull(shared);
		input_harness_wait_file_info(shared);
		GtkWidget *title = find_named(shared, "file-info-title");

		g_assert_nonnull(title);
		g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(title)), ==, "Rain");
		input_harness_close_file_info(shared);
	}
	else
	{
		g_assert_null(shared);
		GtkWidget *general = find_top_level_title("File Info - ");

		g_assert_nonnull(general);
		gtk_window_destroy(GTK_WINDOW(general));
	}
}

static void test_ownership(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ownership");
	GError *error = NULL;
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 48000, 1, "tone.wav", NULL, &error);
	gchar *root = g_dir_make_tmp("xmms-ffaudio-owner-XXXXXX", NULL);
	gchar *plugin_dir = g_build_filename(root, "plugins", NULL);
	gchar *user_dir = g_build_filename(root, "user", NULL);
	gchar *dev_dir = g_build_filename(root, "dev", NULL);
	gchar *input_dir = g_build_filename(plugin_dir, "Input", NULL);
	gchar *ffaudio_path;
	gchar *wav_path;

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_assert_nonnull(root);
	g_assert_cmpint(g_mkdir_with_parents(input_dir, 0700), ==, 0);
	g_assert_cmpint(g_mkdir_with_parents(user_dir, 0700), ==, 0);
	g_assert_cmpint(g_mkdir_with_parents(dev_dir, 0700), ==, 0);
	ffaudio_path = copy_module(FFAUDIO_MODULE, plugin_dir, "libffaudio.so");
	wav_path = copy_module(WAV_MODULE, plugin_dir, "libwav.so");
	g_setenv("XMMS_PLUGIN_DIR", plugin_dir, TRUE);
	g_setenv("XMMS_DEV_PLUGIN_DIR", dev_dir, TRUE);
	g_setenv("XMMS_USER_DIR", user_dir, TRUE);
	memset(&cfg, 0, sizeof cfg);
	input_harness_set_format(NULL);

	init_plugins();
	InputPlugin *ffaudio = find_plugin("libffaudio.so");
	InputPlugin *wav = find_plugin("libwav.so");

	g_assert_nonnull(ffaudio);
	g_assert_nonnull(wav);
	InputPlugin *first = g_list_nth_data(get_input_list(), 0);
	InputPlugin *second = g_list_nth_data(get_input_list(), 1);

	g_assert_true(first == ffaudio);
	g_assert_true(second == wav);
	g_assert_true(ffaudio->configure != NULL);
	g_assert_true(input_check_file(path));
	assert_title_owner(path, TRUE);
	assert_playlist_owner(ffaudio, path);
	assert_file_info_owner(path, TRUE);

	/* A persisted disabled_iplugins entry makes the legacy plugin take over. */
	cleanup_plugins();
	disabled_iplugins = NULL;
	cfg.disabled_iplugins = g_strdup("libffaudio.so");
	init_plugins();
	ffaudio = find_plugin("libffaudio.so");
	wav = find_plugin("libwav.so");

	g_assert_nonnull(ffaudio);
	g_assert_nonnull(wav);
	gboolean ffaudio_disabled = g_list_find(disabled_iplugins, ffaudio) != NULL;
	gboolean wav_disabled = g_list_find(disabled_iplugins, wav) != NULL;

	g_assert_true(ffaudio_disabled);
	g_assert_false(wav_disabled);
	assert_title_owner(path, FALSE);
	assert_playlist_owner(wav, path);
	assert_file_info_owner(path, FALSE);

	/* Re-enabling restores the deterministic first enabled claimant. */
	cleanup_plugins();
	disabled_iplugins = NULL;
	cfg.disabled_iplugins = g_strdup("");
	init_plugins();
	ffaudio = find_plugin("libffaudio.so");
	g_assert_nonnull(ffaudio);
	assert_title_owner(path, TRUE);
	assert_file_info_owner(path, TRUE);

	cleanup_plugins();
	disabled_iplugins = NULL;
	g_free(cfg.disabled_iplugins);
	cfg.disabled_iplugins = NULL;
	g_unsetenv("XMMS_PLUGIN_DIR");
	g_unsetenv("XMMS_DEV_PLUGIN_DIR");
	g_free(info_title);
	g_remove(ffaudio_path);
	g_remove(wav_path);
	g_free(ffaudio_path);
	g_free(wav_path);
	g_rmdir(input_dir);
	g_free(input_dir);
	g_rmdir(plugin_dir);
	g_free(plugin_dir);
	g_rmdir(user_dir);
	g_free(user_dir);
	g_rmdir(dev_dir);
	g_free(dev_dir);
	g_free(root);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio/ownership/first-enabled-claimant",
			test_ownership);
	return g_test_run();
}
