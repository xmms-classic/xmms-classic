#include <math.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "xmms.h"
#include "controlsocket.h"
#include "control_backend.h"
#include "control_dispatch.h"
#include "controlsocket_internal.h"
#include "eq_gain.h"
#include "eq_state.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"

#include "test-ctrlserver-support.h"

Config cfg;
Skin *skin = NULL;

static FakeBackend fake;
static XmmsCtrlBackend test_backend;
static gint quit_calls;
static gint eq_calls;
static gint eq_on;
static gfloat eq_preamp;
static gfloat eq_bands[10];

gboolean get_input_playing(void) { return TRUE; }
gboolean get_input_paused(void) { return FALSE; }
int input_get_time(void) { return -1; }
void input_get_volume(int *left, int *right) { *left = *right = 50; }
gint get_playlist_position(void) { return 0; }
gint get_playlist_length(void) { return 0; }
gchar *playlist_get_filename(gint pos) { (void) pos; return NULL; }
gchar *playlist_get_songtitle(gint pos) { (void) pos; return NULL; }
gint playlist_get_songtime(gint pos) { return pos; }
void mainwin_get_song_info(int *rate, int *freq, int *chn)
{
	*rate = 44100;
	*freq = 44100;
	*chn = 2;
}
gint get_playlist_queue_length(void) { return 0; }
int playlist_get_playqueue_position_from_playlist_position(int pos)
{
	return pos;
}
int playlist_get_playlist_position_from_playqueue_position(int pos)
{
	return pos;
}
void mainwin_quit_cb(void) { g_atomic_int_add(&quit_calls, 1); }

guint playlist_ins_url_string(gchar *string, glong pos)
{
	(void) string;
	(void) pos;
	return 0;
}
void playlist_delete_index(glong index) { (void) index; }
gint playlist_get_current_length(void) { return 0; }
void playlist_queue_remove(int pos) { (void) pos; }
void playlist_clear_queue(void) {}
void playlistwin_show(gboolean show) { (void) show; }
void equalizerwin_show(gboolean show) { (void) show; }
void load_skin(const gchar *path) { (void) path; }
void prefs_client_show(const gchar *origin, gboolean vis_page)
{
	(void) origin;
	(void) vis_page;
}
void prefs_client_show_about(const gchar *origin) { (void) origin; }
void mainwin_set_always_on_top(gboolean always) { (void) always; }
void input_seek(int time) { (void) time; }
void input_set_volume(int left, int right)
{
	(void) left;
	(void) right;
}
void local_action_playlist_clear(void) {}
void local_action_playqueue_add(gint pos) { (void) pos; }
void local_action_set_playlist_pos(gint pos) { (void) pos; }
void local_action_playlist_prev(void) {}
void local_action_playlist_next(void) {}
void local_action_play(void) {}
void local_action_pause(void) {}
void local_action_stop(void) {}
void local_action_play_pause(void) {}
void local_action_eject(void) {}
void local_action_toggle_shuffle(void) {}
void local_action_toggle_repeat(void) {}
void local_action_toggle_advance(void) {}
void local_action_main_win_toggle(gboolean show) { (void) show; }
void local_action_show_all_windows(void) {}
void local_action_show_skinned_windows(void) {}

gboolean input_set_eq_db(int on, float preamp, const float *bands)
{
	eq_calls++;
	eq_on = on;
	eq_preamp = preamp;
	memcpy(eq_bands, bands, sizeof eq_bands);
	return TRUE;
}

const XmmsCtrlBackend *ctrlsocket_backend(void) { return &test_backend; }
void ctrlsocket_backend_init(XmmsCtrlOutbox *outbox) { (void) outbox; }
void ctrlsocket_backend_shutdown_notify(void) {}
void ctrlsocket_backend_client_closed(gint fd) { (void) fd; }
gboolean ctrlsocket_vis_stream_subscribe(
	gint fd, guint32 request_id, const XmmsCtrlVisStreamRequest *request)
{
	(void) fd; (void) request_id; (void) request;
	return FALSE;
}
void ctrlsocket_vis_stream_tick(void) {}
gboolean ctrlsocket_vis_stream_is_active(gint fd) { (void) fd; return FALSE; }
gint ctrlsocket_vis_stream_wait_ms(void) { return -1; }
void ctrlsocket_backend_shutdown(void) {}
void ctrlsocket_backend_reap(void) {}
XmmsCtrlServeResult ctrlsocket_run_extended(PacketNode *pkt,
					    GByteArray **reply)
{
	(void) pkt;
	*reply = g_byte_array_new();
	return XMMS_CTRL_SERVE_CLOSE;
}
XmmsCtrlServeResult ctrlsocket_handle_registration(PacketNode *pkt,
						   GByteArray **reply)
{
	(void) pkt;
	*reply = g_byte_array_new();
	return XMMS_CTRL_SERVE_CLOSE;
}
void ctrlsocket_registration_replied(gint fd) { (void) fd; }

static gfloat legacy_of(gfloat db)
{
	gfloat legacy = 0.0f;

	g_assert_true(eq_gain_db_to_legacy(db, &legacy));
	return legacy;
}

static gfloat db_of(gfloat legacy)
{
	gfloat db = 0.0f;

	g_assert_true(eq_gain_legacy_to_db(legacy, &db));
	return db;
}

static void reset_state(void)
{
	static const gfloat zeros[10] = { 0 };

	memset(&cfg, 0, sizeof cfg);
	cfg.equalizer_active = TRUE;
	eq_calls = 0;
	eq_on = 0;
	eq_preamp = 0.0f;
	memset(eq_bands, 0, sizeof eq_bands);
	equalizerwin_set_values(0.0f, zeros);
	eq_calls = 0;
}

static void pump_owner(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static void socket_up(void)
{
	cfg.allow_multiple_instances = TRUE;
	g_assert_true(setup_ctrlsocket());
	start_ctrlsocket();
}

static void socket_down(void)
{
	cleanup_ctrlsocket();
}

static void assert_state(gfloat preamp, const gfloat *bands)
{
	guint i;

	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, preamp, 1e-5);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[i],
					       bands[i], 1e-5);
}

static void test_roundtrip_order(void)
{
	static const gfloat db_preamp = 6.0f;
	static const gfloat db_bands[10] = {
		-12.0f, -8.0f, -4.0f, 0.0f, 2.0f,
		3.5f, 5.0f, 8.0f, 11.0f, 12.0f
	};
	static const gfloat legacy_preamp = 4.0f;
	static const gfloat legacy_bands[10] = {
		2.0f, 4.0f, 6.0f, 8.0f, 10.0f,
		-2.0f, -4.0f, -6.0f, -8.0f, -10.0f
	};
	gfloat preamp = 0.0f;
	gfloat *bands = NULL;
	gfloat expected[10];
	guint i;

	reset_state();
	socket_up();
	equalizerwin_set_values(db_preamp, db_bands);
	eq_calls = 0;

	xmms_remote_get_eq(0, &preamp, &bands);
	g_assert_nonnull(bands);
	g_assert_cmpfloat_with_epsilon(preamp, legacy_of(db_preamp), 1e-4);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(bands[i], legacy_of(db_bands[i]),
					       1e-4);
	g_free(bands);
	bands = NULL;

	g_assert_cmpfloat_with_epsilon(xmms_remote_get_eq_preamp(0),
				       legacy_of(db_preamp), 1e-4);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(xmms_remote_get_eq_band(0, i),
					       legacy_of(db_bands[i]), 1e-4);

	xmms_remote_set_eq(0, legacy_preamp, (float *) legacy_bands);
	pump_owner();
	for (i = 0; i < 10; i++)
		expected[i] = db_of(legacy_bands[i]);
	assert_state(db_of(legacy_preamp), expected);
	g_assert_cmpint(eq_calls, >, 0);
	g_assert_cmpint(eq_on, ==, TRUE);
	g_assert_cmpfloat_with_epsilon(eq_preamp, db_of(legacy_preamp), 1e-4);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(eq_bands[i],
					       db_of(legacy_bands[i]), 1e-4);

	xmms_remote_set_eq_preamp(0, -7.0f);
	pump_owner();
	assert_state(db_of(-7.0f), expected);

	xmms_remote_set_eq_band(0, 3, 9.0f);
	pump_owner();
	expected[3] = db_of(9.0f);
	assert_state(db_of(-7.0f), expected);
	socket_down();
}

static void test_rejects_nonfinite(void)
{
	const gfloat bands[10] = {
		1.0f, -1.0f, 2.0f, -2.0f, 3.0f,
		-3.0f, 4.0f, -4.0f, 5.0f, -5.0f
	};
	gfloat db_bands[10];
	gfloat saved_preamp;
	gfloat saved_bands[10];
	gfloat bad[10];
	gint saved_calls;
	guint i;

	reset_state();
	socket_up();
	xmms_remote_set_eq(0, 2.0f, (float *) bands);
	pump_owner();
	for (i = 0; i < 10; i++)
		db_bands[i] = db_of(bands[i]);
	saved_preamp = cfg.equalizer_preamp;
	memcpy(saved_bands, cfg.equalizer_bands, sizeof saved_bands);
	saved_calls = eq_calls;

	memcpy(bad, bands, sizeof bad);
	bad[5] = NAN;
	xmms_remote_set_eq(0, 9.0f, bad);
	pump_owner();
	memcpy(bad, bands, sizeof bad);
	bad[9] = INFINITY;
	xmms_remote_set_eq(0, 9.0f, bad);
	pump_owner();
	memcpy(bad, bands, sizeof bad);
	bad[0] = -INFINITY;
	xmms_remote_set_eq(0, 9.0f, bad);
	pump_owner();
	xmms_remote_set_eq(0, NAN, (float *) bands);
	pump_owner();
	xmms_remote_set_eq(0, INFINITY, (float *) bands);
	pump_owner();
	xmms_remote_set_eq_preamp(0, NAN);
	pump_owner();
	xmms_remote_set_eq_band(0, 2, INFINITY);
	pump_owner();
	xmms_remote_set_eq_band(0, 2, -INFINITY);
	pump_owner();

	g_assert_cmpint(eq_calls, ==, saved_calls);
	assert_state(saved_preamp, saved_bands);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, db_of(2.0f), 1e-5);
	assert_state(db_of(2.0f), db_bands);
	socket_down();
}

static void test_clamps_finite(void)
{
	const gfloat bands[10] = {
		100.0f, -100.0f, 20.0f, -20.0f, 0.0f,
		5.0f, -5.0f, 100.0f, -100.0f, 1.0f
	};
	gfloat expected[10] = {
		12.0f, -12.0f, 12.0f, -12.0f, 0.0f,
		db_of(5.0f), db_of(-5.0f), 12.0f, -12.0f, db_of(1.0f)
	};
	gfloat preamp = 0.0f;
	gfloat *got = NULL;
	guint i;

	reset_state();
	socket_up();
	xmms_remote_set_eq(0, 100.0f, (float *) bands);
	pump_owner();
	assert_state(12.0f, expected);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, 12.0f, 1e-5);
	g_assert_cmpfloat_with_epsilon(eq_preamp, 12.0f, 1e-4);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(eq_bands[i], expected[i], 1e-4);

	xmms_remote_get_eq(0, &preamp, &got);
	g_assert_nonnull(got);
	g_assert_cmpfloat_with_epsilon(preamp, legacy_of(12.0f), 1e-4);
	g_assert_cmpfloat_with_epsilon(preamp, 19.9316f, 0.0001f);
	g_assert_cmpfloat_with_epsilon(got[0], legacy_of(12.0f), 1e-4);
	g_assert_cmpfloat_with_epsilon(got[1], legacy_of(-12.0f), 1e-4);
	g_free(got);

	xmms_remote_set_eq_preamp(0, -100.0f);
	pump_owner();
	assert_state(-12.0f, expected);
	xmms_remote_set_eq_band(0, 4, 100.0f);
	pump_owner();
	expected[4] = 12.0f;
	assert_state(-12.0f, expected);
	socket_down();
}

int main(int argc, char **argv)
{
	gchar *instance = g_strdup_printf("test-eq-%d", getpid());

	g_test_init(&argc, &argv, NULL);
	g_setenv("XMMS_SOCKET_ABSTRACT", "1", TRUE);
	g_setenv("SNAP_INSTANCE_NAME", instance, TRUE);
	g_free(instance);
	test_backend = fake_backend(&fake);
	reset_state();
	g_test_add_func("/controlsocket-eq/roundtrip-order",
			test_roundtrip_order);
	g_test_add_func("/controlsocket-eq/rejects-nonfinite",
			test_rejects_nonfinite);
	g_test_add_func("/controlsocket-eq/clamps-finite",
			test_clamps_finite);
	return g_test_run();
}
