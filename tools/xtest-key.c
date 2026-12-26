/*  One XTest key sequence per invocation; Preferences harness tool. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <glib.h>

static void tap_key(Display *display, KeyCode code)
{
	XTestFakeKeyEvent(display, code, True, CurrentTime);
	XSync(display, False);
	XTestFakeKeyEvent(display, code, False, CurrentTime);
	XSync(display, False);
}

int main(int argc, char **argv)
{
	const gchar *display_name;
	Display *display;
	const gchar *focus = NULL;
	gint base = 1;
	gint key_index;
	gint i;

	/* Optional --focus <window> sets keyboard focus first. */
	if (argc > 3 && g_strcmp0(argv[1], "--focus") == 0)
	{
		focus = argv[2];
		base = 3;
	}
	if (argc - base < 2)
	{
		g_printerr("usage: xtest-key [--focus <window>] <display> "
			   "<keysym> [modifier...]\n");
		return 2;
	}
	display_name = argv[base];
	display = XOpenDisplay(display_name);
	if (!display)
	{
		g_printerr("cannot open display %s\n", display_name);
		return 1;
	}
	if (focus)
	{
		Window window = (Window) g_ascii_strtoull(focus, NULL, 16);

		XSetInputFocus(display, window, RevertToParent, CurrentTime);
		XSync(display, False);
		g_usleep(50000);
	}
	key_index = base + 1;
	for (i = argc - 1; i >= key_index; i--)
	{
		KeySym keysym = XStringToKeysym(argv[i]);
		KeyCode code;

		if (keysym == NoSymbol)
		{
			g_printerr("unknown keysym %s\n", argv[i]);
			XCloseDisplay(display);
			return 1;
		}
		code = XKeysymToKeycode(display, keysym);
		if (!code)
		{
			g_printerr("no keycode for %s\n", argv[i]);
			XCloseDisplay(display);
			return 1;
		}
		if (i == key_index)
			tap_key(display, code);
		else
		{
			XTestFakeKeyEvent(display, code, True, CurrentTime);
			XSync(display, False);
		}
	}
	for (i = argc - 1; i > key_index; i--)
	{
		KeyCode code = XKeysymToKeycode(display,
						XStringToKeysym(argv[i]));

		XTestFakeKeyEvent(display, code, False, CurrentTime);
		XSync(display, False);
	}
	XCloseDisplay(display);
	return 0;
}
