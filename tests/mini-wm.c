/* Mini window manager for the popup tests: SubstructureRedirect on the
 * root, transients without USPosition centered on their parent, plain
 * windows mapped in place, ConfigureRequests honored. Built as a
 * standalone process (MINI_WM_STANDALONE) or linked in-process. */
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>

#include "mini-wm.h"

Display *mini_wm_dpy = NULL;
static Window mini_wm_root = None;

static int mini_wm_ignore_handler(Display * dpy, XErrorEvent * e)
{
	return 0;
}

static void mini_wm_center_transient(Window xid)
{
	Window parent = None;
	XSizeHints hints;
	long supplied = 0;

	if (!XGetTransientForHint(mini_wm_dpy, xid, &parent) || parent == None)
		return;
	if (!(XGetWMNormalHints(mini_wm_dpy, xid, &hints, &supplied) &&
	      (hints.flags & USPosition)))
	{
		XWindowAttributes wa, pa;
		Window child;
		int px = 0, py = 0;

		if (XGetWindowAttributes(mini_wm_dpy, xid, &wa) &&
		    XGetWindowAttributes(mini_wm_dpy, parent, &pa) &&
		    XTranslateCoordinates(mini_wm_dpy, parent, mini_wm_root,
					  0, 0, &px, &py, &child))
		{
			XMoveWindow(mini_wm_dpy, xid,
				    px + (pa.width - wa.width) / 2,
				    py + (pa.height - wa.height) / 2);
		}
	}
}

static gboolean mini_wm_is_fullscreen(Window xid, Atom state,
				       Atom fullscreen)
{
	Atom type = None;
	int format = 0;
	unsigned long count = 0;
	unsigned long after = 0;
	unsigned char *data = NULL;
	gboolean found = FALSE;

	if (XGetWindowProperty(mini_wm_dpy, xid, state, 0, 32, False,
			       XA_ATOM, &type, &format, &count, &after,
			       &data) == Success && data)
	{
		Atom *atoms = (Atom *) data;
		unsigned long i;

		for (i = 0; i < count; i++)
		{
			if (atoms[i] == fullscreen)
				found = TRUE;
		}
		XFree(data);
	}
	return found;
}

static void mini_wm_set_fullscreen(Window xid, gboolean enabled)
{
	Atom state = XInternAtom(mini_wm_dpy, "_NET_WM_STATE", False);
	Atom fullscreen = XInternAtom(mini_wm_dpy,
				      "_NET_WM_STATE_FULLSCREEN", False);
	Atom type = None;
	int format = 0;
	unsigned long count = 0;
	unsigned long after = 0;
	unsigned char *data = NULL;
	Atom atoms[32];
	unsigned long kept = 0;
	unsigned long i;

	if (XGetWindowProperty(mini_wm_dpy, xid, state, 0, 32, False,
			       XA_ATOM, &type, &format, &count, &after,
			       &data) == Success && data)
	{
		Atom *existing = (Atom *) data;

		for (i = 0; i < count && kept < G_N_ELEMENTS(atoms); i++)
		{
			if (existing[i] != fullscreen)
				atoms[kept++] = existing[i];
		}
		XFree(data);
	}
	if (enabled && kept < G_N_ELEMENTS(atoms))
		atoms[kept++] = fullscreen;
	XChangeProperty(mini_wm_dpy, xid, state, XA_ATOM, 32,
			PropModeReplace, (unsigned char *) atoms, kept);
	if (enabled)
	{
		XWindowAttributes attributes;

		if (XGetWindowAttributes(mini_wm_dpy, mini_wm_root,
					 &attributes))
			XMoveResizeWindow(mini_wm_dpy, xid, 0, 0,
					  attributes.width,
					  attributes.height);
	}
}

static void mini_wm_handle_state(Window xid, const XClientMessageEvent *e)
{
	Atom fullscreen = XInternAtom(mini_wm_dpy,
				      "_NET_WM_STATE_FULLSCREEN", False);
	gboolean enabled;

	if ((Atom) e->data.l[1] != fullscreen &&
	    (Atom) e->data.l[2] != fullscreen)
		return;
	if (e->data.l[0] == 2)
	{
		Atom state = XInternAtom(mini_wm_dpy, "_NET_WM_STATE",
					 False);

		enabled = !mini_wm_is_fullscreen(xid, state, fullscreen);
	}
	else
		enabled = e->data.l[0] == 1;
	mini_wm_set_fullscreen(xid, enabled);
}

gboolean mini_wm_take_over(void)
{
	Atom supported;
	Atom hints[2];

	mini_wm_dpy = XOpenDisplay(NULL);
	if (!mini_wm_dpy)
		return FALSE;
	mini_wm_root = DefaultRootWindow(mini_wm_dpy);
	XSetErrorHandler(mini_wm_ignore_handler);
	XSelectInput(mini_wm_dpy, mini_wm_root,
		     SubstructureRedirectMask | SubstructureNotifyMask);
	hints[0] = XInternAtom(mini_wm_dpy, "_NET_WM_STATE", False);
	hints[1] = XInternAtom(mini_wm_dpy,
			       "_NET_WM_STATE_FULLSCREEN", False);
	supported = XInternAtom(mini_wm_dpy, "_NET_SUPPORTED", False);
	XChangeProperty(mini_wm_dpy, mini_wm_root, supported, XA_ATOM, 32,
			PropModeReplace, (unsigned char *) hints, 2);
	XSync(mini_wm_dpy, False);
	XSetErrorHandler(mini_wm_ignore_handler);
	return TRUE;
}

void mini_wm_handle(XEvent * ev)
{
	switch (ev->type)
	{
	case MapRequest:
		mini_wm_center_transient(ev->xmaprequest.window);
		XMapWindow(mini_wm_dpy, ev->xmaprequest.window);
		break;
	case ConfigureRequest:
		{
			XConfigureRequestEvent *e = &ev->xconfigurerequest;
			XWindowChanges wc;

			wc.x = e->x;
			wc.y = e->y;
			wc.width = e->width;
			wc.height = e->height;
			wc.border_width = e->border_width;
			wc.sibling = e->above;
			wc.stack_mode = e->detail;
			XConfigureWindow(mini_wm_dpy, e->window,
					 e->value_mask, &wc);
		}
		break;
	case ClientMessage:
		{
			XClientMessageEvent *e = &ev->xclient;
			Atom state = XInternAtom(mini_wm_dpy,
						 "_NET_WM_STATE", False);

			if (e->format == 32 && e->message_type == state)
				mini_wm_handle_state(e->window, e);
		}
		break;
	default:
		break;
	}
}

void mini_wm_release(void)
{
	if (!mini_wm_dpy)
		return;
	XSetErrorHandler(mini_wm_ignore_handler);
	XCloseDisplay(mini_wm_dpy);
	mini_wm_dpy = NULL;
}

#ifdef MINI_WM_STANDALONE
int main(int argc, char **argv)
{
	XSetErrorHandler(mini_wm_ignore_handler);
	if (!mini_wm_take_over())
		return 1;

	for (;;)
	{
		XEvent ev;

		XNextEvent(mini_wm_dpy, &ev);
		mini_wm_handle(&ev);
		XFlush(mini_wm_dpy);
	}
	return 0;
}
#endif
