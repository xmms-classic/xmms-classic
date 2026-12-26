#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <stdlib.h>
#include <string.h>
#include "../libxmms/trace.h"

int main(int argc, char **argv)
{
	Display *d = XOpenDisplay(NULL);

	if (!d || argc < 2)
		return 1;
	Window w = strtoul(argv[1], NULL, 0);
	Atom state = XInternAtom(d, "_NET_WM_STATE", False);
	Atom full = XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False);
	guint previous = 0;

	if (argc > 2 && !strcmp(argv[2], "scope"))
	{
		XWindowAttributes attrs;
		char *name = NULL;

		if (!XFetchName(d, w, &name) || strcmp(name, "Blur scope") ||
		    !XGetWindowAttributes(d, w, &attrs) || attrs.map_state != IsViewable ||
		    attrs.width != 256 || attrs.height != 128)
			g_error("Expected a mapped 256x128 Blur scope window");
		XFree(name);
		XMoveWindow(d, w, 400, 300);
		XRaiseWindow(d, w);
		g_autofree char *target = g_strdup_printf(
			"title=Blur scope xid=0x%lx window=256x128 region=250x100+0+0", w);
		xmms_trace_stage("vis.target", target);
	}
	else if (argc > 2)
	{
		gboolean on = !strcmp(argv[2], "on");

		if (strcmp(argv[2], "resize"))
			XChangeProperty(d, w, state, XA_ATOM, 32, PropModeReplace,
					(unsigned char *) &full, on);
		XResizeWindow(d, w, on ? 1024 : 640, on ? 768 : 480);
		XSync(d, False);
		return 0;
	}
	for (;;)
	{
		XImage *im = XGetImage(d, w, 0, 0, 250, 100, AllPlanes, ZPixmap);
		guint hash = 0;

		if (!im)
			return 1;
		for (int i = 0; i < im->bytes_per_line * im->height; i += 4)
			hash = 33 * hash + (guchar) im->data[i];
		XDestroyImage(im);
		if (previous && hash != previous)
			xmms_trace_stage("vis.pixels", NULL);
		previous = hash;
		g_usleep(8000);
	}
}
