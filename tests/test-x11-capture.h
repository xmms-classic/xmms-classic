/* Pixel/geometry helpers shared by the X11 integration tests. */
#include <X11/Xlib.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>

#ifndef XMMS_TEST_X11_CAPTURE_H
#define XMMS_TEST_X11_CAPTURE_H

typedef struct
{
	gint x, y, width, height;
} TestWindowBox;

XImage *test_grab_window(Display *display, Window window);
glong test_count_pixel_diffs(XImage *a, XImage *b);
glong test_count_region_pixel_diffs(XImage *a, XImage *b, gint y_start);
void test_wait_for_stable_frame(Display *display, Window window,
				XImage **image_out);
void test_wait_for_stable_region(Display *display, Window window,
				 gint y_start, guint attempts,
				 XImage **image_out);
void test_wait_for_stable_size(Display *display, Window window,
			       guint *width, guint *height);
gboolean test_wait_for_window_geometry(Display *display, Window window,
				       guint expect_w, guint expect_h,
				       guint *got_w, guint *got_h,
				       guint attempts);
void test_wait_for_geometry(Display *display, Window window,
			    TestWindowBox *box);
gboolean test_measure_root_box(Display *display, Window window,
			       TestWindowBox *box);
gboolean test_wait_for_stable_boxes(Display *display,
				    const Window *windows, guint count,
				    TestWindowBox *boxes,
				    guint stable_needed, guint attempts);
guchar test_pixel_channel(unsigned long pixel, unsigned long mask);
GdkPixbuf *test_ximage_to_pixbuf(XImage *image);
gboolean test_pixel_diff(GdkPixbuf *baseline, GdkPixbuf *capture,
			 const TestWindowBox *exclude,
			 guint *differing, guint *first_x, guint *first_y);

#endif
