/* Pixel/geometry helpers shared by the X11 integration tests. */
#include "test-x11-capture.h"

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <glib.h>
#include <string.h>

#define WINDOW_WAIT_DELAY_US 20000
#define SETTLE_ATTEMPTS_FALLBACK 40
#define SIZE_SETTLE_ATTEMPTS 25

XImage *test_grab_window(Display *display, Window window)
{
	XWindowAttributes attributes;
	gboolean ok;
	XImage *image;

	ok = XGetWindowAttributes(display, window, &attributes);
	g_assert_true(ok);
	image = XGetImage(display, window, 0, 0, attributes.width,
			  attributes.height, AllPlanes, ZPixmap);
	g_assert_nonnull(image);
	return image;
}

glong test_count_pixel_diffs(XImage *a, XImage *b)
{
	glong differing = 0;
	gint x, y;

	for (y = 0; y < a->height && y < b->height; y++)
		for (x = 0; x < a->width && x < b->width; x++)
			if (XGetPixel(a, x, y) != XGetPixel(b, x, y))
				differing++;

	return differing;
}

glong test_count_region_pixel_diffs(XImage *a, XImage *b, gint y_start)
{
	glong differing = 0;
	gint x, y;

	for (y = y_start; y < a->height; y++)
		for (x = 0; x < a->width; x++)
			if (XGetPixel(a, x, y) != XGetPixel(b, x, y))
				differing++;

	return differing;
}

void test_wait_for_stable_frame(Display *display, Window window,
				XImage **image_out)
{
	XImage *previous, *current;
	gint stable_reads = 0;
	gint attempt;

	previous = test_grab_window(display, window);
	for (attempt = 0; attempt < SETTLE_ATTEMPTS_FALLBACK; attempt++)
	{
		g_usleep(WINDOW_WAIT_DELAY_US);
		current = test_grab_window(display, window);
		if (test_count_pixel_diffs(previous, current) == 0)
		{
			stable_reads++;
			XDestroyImage(previous);
			previous = current;
			if (stable_reads >= 2)
				break;
		}
		else
		{
			stable_reads = 0;
			XDestroyImage(previous);
			previous = current;
		}
	}
	*image_out = previous;
}

void test_wait_for_stable_region(Display *display, Window window,
				 gint y_start, guint attempts,
				 XImage **image_out)
{
	XImage *previous, *current;
	gint stable_reads = 0;
	guint attempt;

	previous = test_grab_window(display, window);
	for (attempt = 0; attempt < attempts; attempt++)
	{
		g_usleep(WINDOW_WAIT_DELAY_US);
		current = test_grab_window(display, window);
		if (test_count_region_pixel_diffs(previous, current,
						  y_start) == 0)
		{
			stable_reads++;
			XDestroyImage(previous);
			previous = current;
			if (stable_reads >= 2)
				break;
		}
		else
		{
			stable_reads = 0;
			XDestroyImage(previous);
			previous = current;
		}
	}
	*image_out = previous;
}

void test_wait_for_stable_size(Display *display, Window window,
			       guint *width, guint *height)
{
	XWindowAttributes attributes;
	guint previous_width = 0, previous_height = 0;
	gint stable_reads = 0;
	gint attempt;

	for (attempt = 0; attempt < SIZE_SETTLE_ATTEMPTS; attempt++)
	{
		if (!XGetWindowAttributes(display, window, &attributes))
			continue;
		if ((guint) attributes.width == previous_width &&
		    (guint) attributes.height == previous_height &&
		    attributes.width > 0)
		{
			if (++stable_reads >= 2)
			{
				*width = attributes.width;
				*height = attributes.height;
				return;
			}
		}
		else
		{
			stable_reads = 0;
			previous_width = attributes.width;
			previous_height = attributes.height;
		}
		g_usleep(WINDOW_WAIT_DELAY_US);
	}

	*width = previous_width;
	*height = previous_height;
}

gboolean test_wait_for_window_geometry(Display *display, Window window,
				       guint expect_w, guint expect_h,
				       guint *got_w, guint *got_h,
				       guint attempts)
{
	XWindowAttributes attributes;
	guint previous_w = 0, previous_h = 0;
	guint stable = 0;
	guint attempt;

	for (attempt = 0; attempt < attempts; attempt++)
	{
		if (!XGetWindowAttributes(display, window, &attributes))
		{
			g_usleep(WINDOW_WAIT_DELAY_US);
			continue;
		}
		if ((guint) attributes.width == expect_w &&
		    (guint) attributes.height == expect_h)
		{
			if (++stable >= 2)
			{
				*got_w = expect_w;
				*got_h = expect_h;
				return TRUE;
			}
		}
		else
			stable = 0;
		previous_w = attributes.width;
		previous_h = attributes.height;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	*got_w = previous_w;
	*got_h = previous_h;
	return FALSE;
}

gboolean test_measure_root_box(Display *display, Window window,
			       TestWindowBox *box)
{
	XWindowAttributes attributes;
	Window root = DefaultRootWindow(display), child;
	int x = 0, y = 0;

	if (window == None ||
	    !XGetWindowAttributes(display, window, &attributes) ||
	    attributes.map_state != IsViewable ||
	    !XTranslateCoordinates(display, window, root, 0, 0, &x, &y,
				   &child))
		return FALSE;
	box->x = x;
	box->y = y;
	box->width = attributes.width;
	box->height = attributes.height;
	return box->width > 0 && box->height > 0;
}

gboolean test_wait_for_stable_boxes(Display *display,
				    const Window *windows, guint count,
				    TestWindowBox *boxes,
				    guint stable_needed, guint attempts)
{
	TestWindowBox *prev = g_new0(TestWindowBox, count);
	guint attempt, i, stable = 0;
	gboolean found = FALSE;

	for (attempt = 0; attempt < attempts; attempt++)
	{
		gboolean same = TRUE;

		for (i = 0; i < count; i++)
		{
			TestWindowBox cur;

			if (!test_measure_root_box(display, windows[i], &cur))
			{
				same = FALSE;
				break;
			}
			if (prev[i].x != cur.x || prev[i].y != cur.y ||
			    prev[i].width != cur.width ||
			    prev[i].height != cur.height)
				same = FALSE;
			prev[i] = cur;
		}
		if (same && stable > 0)
			stable++;
		else
			stable = same ? 1 : 0;
		if (same && stable >= stable_needed)
		{
			memcpy(boxes, prev, count * sizeof(TestWindowBox));
			found = TRUE;
			break;
		}
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	g_free(prev);
	return found;
}

void test_wait_for_geometry(Display *display, Window window,
			    TestWindowBox *box)
{
	XWindowAttributes attributes;
	gboolean ok;
	gint stable = 0, attempt;
	gint px = -1, py = -1;
	guint pw = 0, ph = 0;

	for (attempt = 0; attempt < SIZE_SETTLE_ATTEMPTS; attempt++)
	{
		g_usleep(WINDOW_WAIT_DELAY_US);
		ok = XGetWindowAttributes(display, window, &attributes);
		g_assert_true(ok);
		if (attributes.x == px && attributes.y == py &&
		    (guint) attributes.width == pw &&
		    (guint) attributes.height == ph)
		{
			if (++stable >= 2)
				break;
		}
		else
		{
			stable = 0;
			px = attributes.x;
			py = attributes.y;
			pw = attributes.width;
			ph = attributes.height;
		}
	}
	ok = XGetWindowAttributes(display, window, &attributes);
	g_assert_true(ok);
	box->x = attributes.x;
	box->y = attributes.y;
	box->width = attributes.width;
	box->height = attributes.height;
}

guchar test_pixel_channel(unsigned long pixel, unsigned long mask)
{
	unsigned int shift, bits, value;

	if (!mask)
		return 0;
	shift = __builtin_ctzl(mask);
	bits = __builtin_popcountl(mask);
	value = (pixel & mask) >> shift;
	if (bits > 8)
		value >>= bits - 8;
	else if (bits < 8)
		value = (value * 255 + ((1u << bits) - 1) / 2) /
			((1u << bits) - 1);

	return (guchar) value;
}

GdkPixbuf *test_ximage_to_pixbuf(XImage *image)
{
	GdkPixbuf *pixbuf;
	guchar *pixels;
	gint stride;
	guint x, y;

	pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8,
				image->width, image->height);
	if (!pixbuf)
		return NULL;
	pixels = gdk_pixbuf_get_pixels(pixbuf);
	stride = gdk_pixbuf_get_rowstride(pixbuf);

	for (y = 0; y < (guint) image->height; y++)
	{
		guchar *row = pixels + y * stride;

		for (x = 0; x < (guint) image->width; x++)
		{
			unsigned long pixel = XGetPixel(image, x, y);

			row[x * 3] = test_pixel_channel(pixel,
							image->red_mask);
			row[x * 3 + 1] = test_pixel_channel(pixel,
							    image->green_mask);
			row[x * 3 + 2] = test_pixel_channel(pixel,
							    image->blue_mask);
		}
	}

	return pixbuf;
}

gboolean test_pixel_diff(GdkPixbuf *baseline, GdkPixbuf *capture,
			 const TestWindowBox *exclude,
			 guint *differing, guint *first_x, guint *first_y)
{
	guint width = gdk_pixbuf_get_width(baseline);
	guint height = gdk_pixbuf_get_height(baseline);
	gint stride_a = gdk_pixbuf_get_rowstride(baseline);
	gint stride_b = gdk_pixbuf_get_rowstride(capture);
	const guchar *pixels_a = gdk_pixbuf_get_pixels(baseline);
	const guchar *pixels_b = gdk_pixbuf_get_pixels(capture);
	gboolean equal = TRUE;
	guint x, y;

	*differing = 0;
	*first_x = 0;
	*first_y = 0;
	for (y = 0; y < height; y++)
	{
		const guchar *row_a = pixels_a + y * stride_a;
		const guchar *row_b = pixels_b + y * stride_b;
		gboolean row_excluded = exclude &&
			y >= (guint) exclude->y &&
			y < (guint) (exclude->y + exclude->height);

		if (!exclude && memcmp(row_a, row_b, width * 3) == 0)
			continue;
		for (x = 0; x < width; x++)
		{
			if (row_excluded &&
			    x >= (guint) exclude->x &&
			    x < (guint) (exclude->x + exclude->width))
				continue;
			if (row_a[x * 3] == row_b[x * 3] &&
			    row_a[x * 3 + 1] == row_b[x * 3 + 1] &&
			    row_a[x * 3 + 2] == row_b[x * 3 + 2])
				continue;
			equal = FALSE;
			if (*differing == 0)
			{
				*first_x = x;
				*first_y = y;
			}
			(*differing)++;
		}
	}

	return equal;
}
