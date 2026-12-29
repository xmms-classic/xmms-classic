/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "../xmms/equalizer_window.c"

Config cfg;
GtkWidget *mainwin;

static InputEqInfo test_eq_info;
static gchar *info_text;
static gint info_releases;

void draw_widget(void *w)
{
	(void) w;
}

gboolean input_set_eq_db(int on, float preamp, const float *bands)
{
	(void) on;
	(void) preamp;
	(void) bands;
	return TRUE;
}

void input_get_eq_info(InputEqInfo * info)
{
	*info = test_eq_info;
}

int inside_widget(gint x, gint y, void *p)
{
	Widget *w = p;

	return x >= w->x && x < w->x + w->width &&
		y >= w->y && y < w->y + w->height && w->visible;
}

gboolean mainwin_keypress(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	(void) w;
	(void) event;
	(void) data;
	return FALSE;
}

void mainwin_set_balance_diff(gint diff)
{
	(void) diff;
}

void mainwin_lock_info_text(gchar * text)
{
	g_free(info_text);
	info_text = g_strdup(text);
}

void mainwin_release_info_text(void)
{
	info_releases++;
}

static void reset_info(void)
{
	g_free(info_text);
	info_text = NULL;
	info_releases = 0;
	memset(&test_eq_info, 0, sizeof (test_eq_info));
}

static EqSlider *make_slider(gint position)
{
	EqSlider *es;

	es = (EqSlider *) g_malloc0(sizeof (EqSlider));
	es->es_widget.x = 0;
	es->es_widget.y = 0;
	es->es_widget.width = 14;
	es->es_widget.height = 63;
	es->es_widget.visible = TRUE;
	es->es_position = position;
	es->es_value = eq_position_to_value(position);
	es->es_band = EQ_STATE_PREAMP;
	return es;
}

static void free_slider(EqSlider * es)
{
	g_free(es);
}

static void place_sliders(void)
{
	gint i;

	equalizerwin_preamp = make_slider(25);
	for (i = 0; i < 10; i++)
	{
		equalizerwin_bands[i] = make_slider(25);
		equalizerwin_bands[i]->es_band = i;
	}
}

static void forget_sliders(void)
{
	gint i;

	free_slider(equalizerwin_preamp);
	equalizerwin_preamp = NULL;
	for (i = 0; i < 10; i++)
	{
		free_slider(equalizerwin_bands[i]);
		equalizerwin_bands[i] = NULL;
	}
}

static void reset_state(void)
{
	memset(&cfg, 0, sizeof (cfg));
	reset_info();
}

static void test_slider_mapping(void)
{
	EqSlider *es;

	reset_state();
	place_sliders();
	es = make_slider(25);

	eqslider_set_position(es, 12.0f);
	g_assert_cmpint(es->es_position, ==, 0);
	g_assert_cmpfloat(es->es_value, ==, 12.0f);

	eqslider_set_position(es, 0.0f);
	g_assert_cmpint(es->es_position, ==, 25);
	g_assert_cmpfloat(es->es_value, ==, 0.0f);

	eqslider_set_position(es, -12.0f);
	g_assert_cmpint(es->es_position, ==, 50);
	g_assert_cmpfloat(es->es_value, ==, -12.0f);

	eqslider_set_position(es, 100.0f);
	g_assert_cmpint(es->es_position, ==, 0);
	eqslider_set_position(es, -100.0f);
	g_assert_cmpint(es->es_position, ==, 50);

	eqslider_set_position(es, 0.73f);
	g_assert_cmpint(es->es_position, ==, 23);
	g_assert_cmpfloat(es->es_value, ==, 0.73f);
	eqslider_set_position(es, -0.73f);
	g_assert_cmpint(es->es_position, ==, 27);
	g_assert_cmpfloat(es->es_value, ==, -0.73f);

	eqslider_set_position(es, 0.24f);
	g_assert_cmpint(es->es_position, ==, 25);
	g_assert_cmpfloat(es->es_value, ==, 0.24f);

	g_assert_cmpint(eq_position_clamp(24), ==, 25);
	g_assert_cmpint(eq_position_clamp(26), ==, 25);

	free_slider(es);
	forget_sliders();
}

static void test_pointer_drag(void)
{
	EqSlider *es;
	WidgetEvent event = { 0 };
	const gint snap_positions[] = { 24, 25, 26 };
	guint i;

	reset_state();
	place_sliders();
	es = equalizerwin_bands[0];
	es->es_band = 0;
	eqslider_set_position(es, 0.0f);

	event.type = WIDGET_EVENT_PRESS;
	event.button = 1;
	event.x = 4;
	event.y = 25 + 4;
	eqslider_button_press_cb(NULL, &event, es);
	g_assert_true(es->es_isdragging);
	g_assert_cmpint(es->es_drag_y, ==, 4);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.0f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +0.0 DB");

	event.y = 10 + 4;
	eqslider_motion_cb(NULL, &event, es);
	g_assert_cmpint(es->es_drag_y, ==, 4);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 7.2f, 1e-5);
	g_assert_cmpint(es->es_position, ==, 10);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +7.2 DB");

	for (i = 0; i < G_N_ELEMENTS(snap_positions); i++)
	{
		event.y = snap_positions[i] + 4;
		eqslider_motion_cb(NULL, &event, es);
		g_assert_cmpfloat(cfg.equalizer_bands[0], ==, 0.0f);
		g_assert_cmpint(es->es_position, ==, 25);
		g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +0.0 DB");
	}

	eqslider_set_position(es, 0.0f);
	event.y = 50;
	eqslider_button_press_cb(NULL, &event, es);
	g_assert_cmpint(es->es_drag_y, ==, 5);
	g_assert_cmpint(es->es_position, ==, 45);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], -9.6f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: -9.6 DB");

	event.y = 15;
	eqslider_motion_cb(NULL, &event, es);
	g_assert_cmpint(es->es_position, ==, 10);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 7.2f, 1e-5);

	eqslider_button_release_cb(NULL, &event, es);
	g_assert_false(es->es_isdragging);
	g_assert_cmpint(info_releases, ==, 1);

	forget_sliders();
}

static void test_keyboard_input(void)
{
	EqSlider *band0, *band9, *preamp;
	WidgetEvent event = { 0 };

	reset_state();
	place_sliders();
	band0 = equalizerwin_bands[0];
	band9 = equalizerwin_bands[9];
	preamp = equalizerwin_preamp;
	eqslider_set_position(band0, 0.0f);
	eqslider_set_position(preamp, 0.0f);

	event.type = WIDGET_EVENT_KEY;
	event.keyval = GDK_KEY_1;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.96f, 1e-5);
	g_assert_cmpfloat_with_epsilon(band0->es_value, 0.96f, 1e-5);
	g_assert_cmpint(band0->es_position, ==, eq_value_to_position(0.96f));
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +1.0 DB");

	event.keyval = GDK_KEY_q;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.0f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +0.0 DB");

	event.keyval = GDK_KEY_quoteleft;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, 0.96f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: PREAMP: +1.0 DB");

	event.keyval = GDK_KEY_Tab;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, 0.0f, 1e-5);

	eqslider_set_position(band9, 12.0f);
	event.keyval = GDK_KEY_0;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat(cfg.equalizer_bands[9], ==, 12.0f);
	eqslider_set_position(band9, -12.0f);
	event.keyval = GDK_KEY_p;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat(cfg.equalizer_bands[9], ==, -12.0f);

	eqslider_set_position(band0, 0.05f);
	event.keyval = GDK_KEY_1;
	g_assert_true(equalizerwin_keypress(NULL, &event, NULL));
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 1.01f, 1e-5);
	g_assert_cmpint(band0->es_position, ==, eq_value_to_position(1.01f));
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +1.0 DB");

	forget_sliders();
}

static void test_wheel_input(void)
{
	EqSlider *es;
	WidgetEvent event = { 0 };

	reset_state();
	place_sliders();
	es = equalizerwin_bands[0];
	es->es_band = 0;
	eqslider_set_position(es, 0.0f);

	eqslider_scroll(es, -1);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.96f, 1e-5);
	g_assert_cmpint(es->es_position, ==, eq_value_to_position(0.96f));
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +1.0 DB");

	eqslider_scroll(es, 1);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.0f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +0.0 DB");

	eqslider_scroll(es, 1);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], -0.96f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: -1.0 DB");

	eqslider_set_position(es, 12.0f);
	eqslider_scroll(es, -1);
	g_assert_cmpfloat(cfg.equalizer_bands[0], ==, 12.0f);
	eqslider_set_position(es, -12.0f);
	eqslider_scroll(es, 1);
	g_assert_cmpfloat(cfg.equalizer_bands[0], ==, -12.0f);

	eqslider_set_position(es, 0.0f);
	event.type = WIDGET_EVENT_PRESS;
	event.button = 4;
	event.x = 4;
	event.y = 4;
	eqslider_button_press_cb(NULL, &event, es);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.96f, 1e-5);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +1.0 DB");
	event.button = 5;
	eqslider_button_press_cb(NULL, &event, es);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0], 0.0f, 1e-5);

	forget_sliders();
}

static void test_feedback_input_states(void)
{
	EqSlider *es;

	reset_state();
	place_sliders();
	es = equalizerwin_bands[0];
	es->es_band = 0;
	eqslider_set_position(es, 1.25f);

	test_eq_info.playing = TRUE;
	test_eq_info.available = TRUE;
	test_eq_info.native = FALSE;
	eqslider_set_mainwin_text(es);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +1.2 DB");

	test_eq_info.native = TRUE;
	test_eq_info.has_frequencies = TRUE;
	test_eq_info.frequencies[0] = 21.5332;
	eqslider_set_mainwin_text(es);
	g_assert_cmpstr(info_text, ==, "EQ: 21.53HZ: +1.2 DB");

	test_eq_info.available = FALSE;
	eqslider_set_mainwin_text(es);
	g_assert_cmpstr(info_text, ==, "EQ UNAVAILABLE: 31.25HZ: +1.2 DB");

	test_eq_info.playing = FALSE;
	eqslider_set_mainwin_text(es);
	g_assert_cmpstr(info_text, ==, "EQ: 31.25HZ: +1.2 DB");

	eqslider_set_position(equalizerwin_preamp, -0.96f);
	eqslider_set_mainwin_text(equalizerwin_preamp);
	g_assert_cmpstr(info_text, ==, "EQ: PREAMP: -1.0 DB");

	g_free(info_text);
	info_text = NULL;
	forget_sliders();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/equalizer-window/slider-mapping",
			test_slider_mapping);
	g_test_add_func("/equalizer-window/pointer-drag",
			test_pointer_drag);
	g_test_add_func("/equalizer-window/keyboard-input",
			test_keyboard_input);
	g_test_add_func("/equalizer-window/wheel-input",
			test_wheel_input);
	g_test_add_func("/equalizer-window/feedback-input-states",
			test_feedback_input_states);

	return g_test_run();
}
