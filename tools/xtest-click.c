/*  One XTest pointer click per invocation; Preferences harness tool. */
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
	const gchar *display_name;
	gint x;
	gint y;
	Display *display;

	if (argc != 4)
	{
		g_printerr("usage: xtest-click <display> <x> <y>\n");
		return 2;
	}
	display_name = argv[1];
	x = atoi(argv[2]);
	y = atoi(argv[3]);
	display = XOpenDisplay(display_name);
	if (!display)
	{
		g_printerr("cannot open display %s\n", display_name);
		return 1;
	}
	XTestFakeButtonEvent(display, 1, True, CurrentTime);
	XSync(display, False);
	XTestFakeButtonEvent(display, 1, False, CurrentTime);
	XSync(display, False);
	XCloseDisplay(display);
	return 0;
}
