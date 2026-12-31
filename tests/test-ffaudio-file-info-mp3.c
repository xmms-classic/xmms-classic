#include <locale.h>
#include <string.h>
#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include <libxmms/work.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "file-info-dialog-test.h"

static void assert_editable_tag(GtkWidget *dialog, const char *name,
				const char *expected)
{
	g_assert_cmpstr(file_info_test_entry_text(dialog, name), ==, expected);
}

void ffaudio_test_assert_tagged_mp3(GtkWidget *dialog)
{
	assert_editable_tag(dialog, "file-info-artist", "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"Weather People");
	assert_editable_tag(dialog, "file-info-title", "Rain");
	assert_editable_tag(dialog, "file-info-album", "Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "2");
	assert_editable_tag(dialog, "file-info-track", "3");
	assert_editable_tag(dialog, "file-info-year", "2025-04-12");
	assert_editable_tag(dialog, "file-info-genre", "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==,
			"Frédéric Chopin");
	assert_editable_tag(dialog, "file-info-comment", "Live");
}

static void set_entry(GtkWidget *dialog, const char *name, const char *text)
{
	GtkWidget *entry = file_info_test_find_named(dialog, name);

	g_assert_nonnull(entry);
	g_assert_true(GTK_IS_EDITABLE(entry));
	gtk_editable_set_text(GTK_EDITABLE(entry), text);
}

static void click_button(GtkWidget *dialog, const char *name)
{
	GtkWidget *button = file_info_test_find_named(dialog, name);

	g_assert_nonnull(button);
	g_assert_true(GTK_IS_BUTTON(button));
	g_signal_emit_by_name(button, "clicked");
}

static void assert_button_sensitive(GtkWidget *dialog, const char *name,
				    gboolean expected)
{
	GtkWidget *button = file_info_test_find_named(dialog, name);

	g_assert_nonnull(button);
	g_assert_true(GTK_IS_BUTTON(button));
	g_assert_cmpint(gtk_widget_get_sensitive(button), ==, expected);
}

typedef struct
{
	GMutex lock;
	GCond cond;
	gboolean entered;
	gboolean release;
	gboolean finished;
} WorkGate;

static gpointer gate_run(gpointer data, GCancellable *cancel)
{
	WorkGate *gate = data;

	g_mutex_lock(&gate->lock);
	gate->entered = TRUE;
	g_cond_broadcast(&gate->cond);
	while (!gate->release && !g_cancellable_is_cancelled(cancel))
		g_cond_wait_until(&gate->cond, &gate->lock,
				  g_get_monotonic_time() + 5000);
	gate->finished = TRUE;
	g_cond_broadcast(&gate->cond);
	g_mutex_unlock(&gate->lock);
	return NULL;
}

static void gate_init(WorkGate *gate)
{
	memset(gate, 0, sizeof *gate);
	g_mutex_init(&gate->lock);
	g_cond_init(&gate->cond);
}

static void gate_clear(WorkGate *gate)
{
	g_mutex_clear(&gate->lock);
	g_cond_clear(&gate->cond);
}

static gboolean gate_wait(WorkGate *gate, gboolean finished, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	gboolean reached = FALSE;

	g_mutex_lock(&gate->lock);
	while (!(finished ? gate->finished : gate->entered))
	{
		if (!g_cond_wait_until(&gate->cond, &gate->lock, deadline))
			break;
	}
	reached = finished ? gate->finished : gate->entered;
	g_mutex_unlock(&gate->lock);
	return reached;
}

static void gate_release(WorkGate *gate)
{
	g_mutex_lock(&gate->lock);
	gate->release = TRUE;
	g_cond_broadcast(&gate->cond);
	g_mutex_unlock(&gate->lock);
}

static void start_blockers(WorkGate *first, WorkGate *second,
			   XmmsWork **work_first, XmmsWork **work_second)
{
	gate_init(first);
	gate_init(second);
	*work_first = xmms_work_new(NULL);
	*work_second = xmms_work_new(NULL);
	gboolean submitted = xmms_work_submit(
		*work_first, "test-mp3-block-1", gate_run, first, NULL, NULL,
		NULL, NULL, NULL, NULL);

	g_assert_true(submitted);
	submitted = xmms_work_submit(
		*work_second, "test-mp3-block-2", gate_run, second, NULL, NULL,
		NULL, NULL, NULL, NULL);
	g_assert_true(submitted);
	g_assert_true(gate_wait(first, FALSE, 2000));
	g_assert_true(gate_wait(second, FALSE, 2000));
}

static void stop_blockers(WorkGate *first, WorkGate *second,
			  XmmsWork *work_first, XmmsWork *work_second)
{
	gate_release(first);
	gate_release(second);
	g_assert_true(gate_wait(first, TRUE, 2000));
	g_assert_true(gate_wait(second, TRUE, 2000));
	xmms_work_free(work_first);
	xmms_work_free(work_second);
	gate_clear(first);
	gate_clear(second);
}

static void assert_bitrate_known(GtkWidget *dialog)
{
	const gchar *text = input_harness_info_field(dialog, "bitrate");
	int kbps = 0;

	int matched = sscanf(text, "%d kbps", &kbps);

	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
}

static void test_mp3_editor(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-id3");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "editor");
	g_autofree gchar *mp3 = ffaudio_fixture_encode_mp3(
		ctx, &spec, "editable.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(mp3);

	ffaudio_test_assert_tagged_mp3(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:01");
	assert_bitrate_known(dialog);
	set_entry(dialog, "file-info-title", "Edited Rain");
	set_entry(dialog, "file-info-artist", "Edited Trio");
	set_entry(dialog, "file-info-album", "Edited Weather");
	set_entry(dialog, "file-info-track", "7");
	set_entry(dialog, "file-info-year", "2026");
	set_entry(dialog, "file-info-genre", "Rock");
	set_entry(dialog, "file-info-comment", "Edited Live");
	click_button(dialog, "file-info-save");
	g_assert_null(file_info_test_find_window("file-info"));

	plugin->file_info_box(mp3);
	dialog = file_info_test_find_window("file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	assert_editable_tag(dialog, "file-info-title", "Edited Rain");
	assert_editable_tag(dialog, "file-info-artist", "Edited Trio");
	assert_editable_tag(dialog, "file-info-album", "Edited Weather");
	assert_editable_tag(dialog, "file-info-track", "7");
	assert_editable_tag(dialog, "file-info-year", "2026");
	assert_editable_tag(dialog, "file-info-genre", "Rock");
	assert_editable_tag(dialog, "file-info-comment", "Edited Live");
	input_harness_close_file_info(dialog);
	input_harness_close();
}

static void test_mp3_editor_disable_id3v2(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-id3-v1");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "disable-id3v2");
	g_autofree gchar *mp3 = ffaudio_fixture_encode_mp3(
		ctx, &spec, "id3v1.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *path = g_build_filename(
		ffaudio_vorbis_config_dir(), "config", NULL);
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_boolean(cfg, "ffaudio", "disable_id3v2", TRUE);
	xmms_cfg_write_boolean(cfg, "ffaudio", "tag_override", TRUE);
	xmms_cfg_write_string(cfg, "ffaudio", "tag_format", "%t / %p");
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
	g_autofree gchar *original = NULL;
	gsize original_len = 0;

	gboolean read_original = g_file_get_contents(mp3, &original,
						      &original_len, NULL);

	g_assert_true(read_original);
	gsize audio_end = original_len;

	if (original_len >= 128 &&
	    memcmp(original + original_len - 128, "TAG", 3) == 0)
		audio_end -= 128;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(mp3);

	g_assert_nonnull(dialog);
	assert_editable_tag(dialog, "file-info-title", "");
	assert_editable_tag(dialog, "file-info-artist", "");
	set_entry(dialog, "file-info-title", "Only V1");
	set_entry(dialog, "file-info-artist", "Legacy");
	set_entry(dialog, "file-info-album", "V1 Album");
	set_entry(dialog, "file-info-track", "4");
	set_entry(dialog, "file-info-year", "2026");
	set_entry(dialog, "file-info-genre", "Rock");
	set_entry(dialog, "file-info-comment", "V1 Comment");
	click_button(dialog, "file-info-save");
	g_assert_null(file_info_test_find_window("file-info"));
	g_autofree gchar *saved = NULL;
	gsize saved_len = 0;

	gboolean read_saved = g_file_get_contents(mp3, &saved, &saved_len,
						   NULL);

	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, audio_end + 128);
	g_assert_cmpmem(saved, audio_end, original, audio_end);
	g_assert_cmpmem(saved + audio_end, 3, "TAG", 3);
	g_autofree gchar *v1_title = g_strndup(saved + audio_end + 3, 30);

	g_assert_cmpstr(v1_title, ==, "Only V1");
	g_autofree gchar *v1_artist = g_strndup(saved + audio_end + 33, 30);

	g_assert_cmpstr(v1_artist, ==, "Legacy");
	g_assert_cmpint((guchar) saved[audio_end + 127], ==, 17);
	g_autofree gchar *title = NULL;
	int length = -1;

	plugin->get_song_info(mp3, &title, &length);
	g_assert_cmpstr(title, ==, "Only V1 / Legacy");
	g_assert_cmpint(length, >, 0);
	plugin->file_info_box(mp3);
	dialog = file_info_test_find_window("file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	assert_editable_tag(dialog, "file-info-title", "Only V1");
	assert_editable_tag(dialog, "file-info-artist", "Legacy");
	assert_editable_tag(dialog, "file-info-album", "V1 Album");
	assert_editable_tag(dialog, "file-info-track", "4");
	assert_editable_tag(dialog, "file-info-year", "2026");
	assert_editable_tag(dialog, "file-info-genre", "Rock");
	assert_editable_tag(dialog, "file-info-comment", "V1 Comment");
	input_harness_close_file_info(dialog);
	g_unlink(path);
	input_harness_close();
}

static void test_mp3_probe_readiness(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-probe-ready");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "readiness");
	g_autofree gchar *mp3 = ffaudio_fixture_encode_mp3(
		ctx, &spec, "slow.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	g_autofree gchar *before = NULL;
	gsize before_len = 0;

	gboolean read = g_file_get_contents(mp3, &before, &before_len, NULL);

	g_assert_true(read);
	WorkGate first, second;
	XmmsWork *work_first, *work_second;

	start_blockers(&first, &second, &work_first, &work_second);
	plugin->file_info_box(mp3);
	GtkWidget *dialog = file_info_test_find_window("file-info");

	g_assert_nonnull(dialog);
	gpointer busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");

	g_assert_nonnull(busy);
	assert_button_sensitive(dialog, "file-info-save", FALSE);
	assert_button_sensitive(dialog, "file-info-remove-id3v1", FALSE);
	click_button(dialog, "file-info-save");
	click_button(dialog, "file-info-remove-id3v1");
	g_assert_nonnull(file_info_test_find_window("file-info"));
	g_autofree gchar *during = NULL;
	gsize during_len = 0;

	read = g_file_get_contents(mp3, &during, &during_len, NULL);
	g_assert_true(read);
	g_assert_cmpmem(during, during_len, before, before_len);
	stop_blockers(&first, &second, work_first, work_second);
	g_assert_true(file_info_test_wait_idle(dialog));
	assert_button_sensitive(dialog, "file-info-save", TRUE);
	assert_button_sensitive(dialog, "file-info-remove-id3v1", TRUE);
	assert_editable_tag(dialog, "file-info-title", "Rain");
	input_harness_close_file_info(dialog);

	g_autofree gchar *failed = ffaudio_fixture_encode_mp3(
		ctx, &spec, "failed.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	start_blockers(&first, &second, &work_first, &work_second);
	plugin->file_info_box(failed);
	dialog = file_info_test_find_window("file-info");
	g_assert_nonnull(dialog);
	const char garbage[] = "not an mp3 file";

	gboolean written = g_file_set_contents(failed, garbage,
					       sizeof garbage - 1, NULL);

	g_assert_true(written);
	stop_blockers(&first, &second, work_first, work_second);
	g_assert_true(file_info_test_wait_idle(dialog));
	assert_button_sensitive(dialog, "file-info-save", FALSE);
	assert_button_sensitive(dialog, "file-info-remove-id3v1", FALSE);
	click_button(dialog, "file-info-save");
	click_button(dialog, "file-info-remove-id3v1");
	g_assert_nonnull(file_info_test_find_window("file-info"));
	g_autofree gchar *after = NULL;
	gsize after_len = 0;

	read = g_file_get_contents(failed, &after, &after_len, NULL);
	g_assert_true(read);
	g_assert_cmpmem(after, after_len, garbage, sizeof garbage - 1);
	input_harness_close_file_info(dialog);
	input_harness_close();
}

void ffaudio_register_mp3_file_info_test(void)
{
	g_test_add_func("/ffaudio-file-info/mp3-editor", test_mp3_editor);
	g_test_add_func("/ffaudio-file-info/mp3-editor-disable-id3v2",
			test_mp3_editor_disable_id3v2);
	g_test_add_func("/ffaudio-file-info/mp3-probe-readiness",
			test_mp3_probe_readiness);
}
