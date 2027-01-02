#include <glib.h>
#include <string.h>
#include "xmms.h"

Config cfg;

int skin_get_id(void)
{
	return 1;
}

void skin_draw_pixmap(cairo_t * cr, SkinIndex si, gint xsrc, gint ysrc,
		      gint xdest, gint ydest, gint width, gint height)
{
	(void) cr;
	(void) si;
	(void) xsrc;
	(void) ysrc;
	(void) xdest;
	(void) ydest;
	(void) width;
	(void) height;
}

GdkRGBA *get_skin_color(SkinColorIndex si)
{
	(void) si;
	return NULL;
}

BitmapFont *util_font_load(gchar * name)
{
	(void) name;
	return NULL;
}

gint bitmap_font_text_width(const BitmapFont * font, const gchar * utf8)
{
	(void) font;
	(void) utf8;
	return 0;
}

gint bitmap_font_ascent(const BitmapFont * font)
{
	(void) font;
	return 0;
}

gint bitmap_font_descent(const BitmapFont * font)
{
	(void) font;
	return 0;
}

void bitmap_font_draw(cairo_t * cr, const BitmapFont * font, gint x,
		      gint baseline, const gchar * utf8, const GdkRGBA * color)
{
	(void) cr;
	(void) font;
	(void) x;
	(void) baseline;
	(void) utf8;
	(void) color;
}

void bitmap_font_free(BitmapFont * font)
{
	(void) font;
}

#define LONG_TEXT \
	"Long Track Title That Scrolls Smoothly Across The Player Window " \
	"Without Stopping"

typedef struct
{
	GList *widgets;
	cairo_surface_t *parent;
	TextBox *box;
}
Fixture;

static void fixture_init(Fixture *fixture)
{
	memset(fixture, 0, sizeof (*fixture));
	memset(&cfg, 0, sizeof (cfg));
	cfg.smooth_title_scroll = TRUE;
	fixture->parent = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
						     200, 16);
	fixture->box = create_textbox(&fixture->widgets, fixture->parent, 0,
				      0, 153, TRUE, SKIN_TEXT);
	widget_list_set_owner_visible(fixture->widgets, TRUE);
}

static void fixture_destroy(Fixture *fixture)
{
	free_textbox(fixture->box);
	g_list_free(fixture->widgets);
	cairo_surface_destroy(fixture->parent);
}

static void render(Fixture *fixture)
{
	gboolean redraw = FALSE;

	draw_widget_list(fixture->widgets, &redraw, FALSE);
	clear_widget_list_redraw(fixture->widgets);
}

static void render_text(Fixture *fixture, const gchar *text)
{
	textbox_set_text(fixture->box, (gchar *) text);
	render(fixture);
}

static void dispatch_timer_once(void)
{
	while (!g_main_context_iteration(NULL, TRUE))
		;
}

static void test_cadence_constants(void)
{
	g_assert_cmpint(TEXTBOX_SCROLL_TIMEOUT, ==, 200);
	g_assert_cmpint(TEXTBOX_SCROLL_SMOOTH_TIMEOUT, ==, 30);
	g_assert_cmpint(TEXTBOX_SCROLL_SMOOTH_STEP, ==, 1);
}

static void test_fit_and_visibility_gating(void)
{
	Fixture fixture;
	TextBox *box;

	fixture_init(&fixture);
	box = fixture.box;
	render_text(&fixture, "Track");
	g_assert_false(box->tb_is_scrollable);
	g_assert_cmpint(box->tb_timeout_tag, ==, 0);
	g_assert_cmpint(box->tb_offset, ==, 0);

	render_text(&fixture, LONG_TEXT);
	g_assert_true(box->tb_is_scrollable);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	widget_list_set_owner_visible(fixture.widgets, FALSE);
	g_assert_cmpint(box->tb_timeout_tag, ==, 0);
	widget_list_set_owner_visible(fixture.widgets, TRUE);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	hide_widget(box);
	g_assert_cmpint(box->tb_timeout_tag, ==, 0);
	show_widget(box);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	render_text(&fixture, "Short");
	g_assert_false(box->tb_is_scrollable);
	g_assert_cmpint(box->tb_timeout_tag, ==, 0);
	g_assert_cmpint(box->tb_offset, ==, 0);

	fixture_destroy(&fixture);
}

static void test_scroll_disabled_and_drag(void)
{
	Fixture fixture;
	TextBox *box;
	WidgetEvent event;
	gint dragged;
	gboolean redraw;

	fixture_init(&fixture);
	box = fixture.box;
	render_text(&fixture, LONG_TEXT);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	textbox_set_scroll(box, FALSE);
	g_assert_cmpint(box->tb_timeout_tag, ==, 0);
	g_assert_cmpint(box->tb_offset, ==, 0);
	textbox_set_scroll(box, TRUE);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	memset(&event, 0, sizeof (event));
	event.button = 1;
	event.x = box->tb_widget.x + 1;
	event.y = box->tb_widget.y + 1;
	box->tb_widget.button_press_cb(NULL, &event, box);
	g_assert_true(box->tb_is_dragging);
	g_assert_cmpint(box->tb_timeout_tag, ==, 0);
	clear_widget_list_redraw(fixture.widgets);

	event.x += 12;
	box->tb_widget.motion_cb(NULL, &event, box);
	dragged = box->tb_offset;
	g_assert_cmpint(dragged, !=, 0);
	draw_widget_list(fixture.widgets, &redraw, FALSE);
	g_assert_true(redraw);
	clear_widget_list_redraw(fixture.widgets);

	box->tb_widget.motion_cb(NULL, &event, box);
	g_assert_cmpint(box->tb_offset, ==, dragged);
	draw_widget_list(fixture.widgets, &redraw, FALSE);
	g_assert_false(redraw);

	event.button = 1;
	box->tb_widget.button_release_cb(NULL, &event, box);
	g_assert_false(box->tb_is_dragging);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	fixture_destroy(&fixture);
}

static void test_smooth_and_non_smooth_steps(void)
{
	Fixture fixture;
	TextBox *box;

	fixture_init(&fixture);
	box = fixture.box;
	render_text(&fixture, LONG_TEXT);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);

	cfg.smooth_title_scroll = TRUE;
	dispatch_timer_once();
	g_assert_cmpint(box->tb_offset, ==, TEXTBOX_SCROLL_SMOOTH_STEP);

	cfg.smooth_title_scroll = FALSE;
	textbox_set_scroll(box, FALSE);
	g_assert_cmpint(box->tb_offset, ==, 0);
	textbox_set_scroll(box, TRUE);
	g_assert_cmpint(box->tb_timeout_tag, !=, 0);
	dispatch_timer_once();
	g_assert_cmpint(box->tb_offset, ==, 5);

	fixture_destroy(&fixture);
}

static void test_free_stops_timer(void)
{
	Fixture fixture;
	TextBox *box;
	int tag;

	fixture_init(&fixture);
	box = fixture.box;
	render_text(&fixture, LONG_TEXT);
	tag = box->tb_timeout_tag;
	g_assert_cmpint(tag, !=, 0);
	free_textbox(box);
	g_assert_null(g_main_context_find_source_by_id(NULL, tag));
	g_list_free(fixture.widgets);
	cairo_surface_destroy(fixture.parent);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/title-scroll/cadence-constants",
			test_cadence_constants);
	g_test_add_func("/title-scroll/fit-and-visibility-gating",
			test_fit_and_visibility_gating);
	g_test_add_func("/title-scroll/scroll-disabled-and-drag",
			test_scroll_disabled_and_drag);
	g_test_add_func("/title-scroll/smooth-and-non-smooth-steps",
			test_smooth_and_non_smooth_steps);
	g_test_add_func("/title-scroll/free-stops-timer",
			test_free_stops_timer);
	return g_test_run();
}
