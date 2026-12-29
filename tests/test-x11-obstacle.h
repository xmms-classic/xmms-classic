#ifndef TEST_X11_OBSTACLE_H
#define TEST_X11_OBSTACLE_H

#include <X11/Xlib.h>
#include <glib.h>

static Window test_map_x11_obstacle(Display *display, gint x, gint y,
				   gint width, gint height)
{
	XSetWindowAttributes attrs = {
		.override_redirect = True,
		.background_pixel = 0x808080,
	};
	Window obstacle;

	g_assert_nonnull(display);
	obstacle = XCreateWindow(display, DefaultRootWindow(display), x, y,
				 width, height, 0, CopyFromParent, InputOutput,
				 CopyFromParent,
				 CWOverrideRedirect | CWBackPixel, &attrs);
	XMapRaised(display, obstacle);
	XSync(display, False);
	return obstacle;
}

#endif
