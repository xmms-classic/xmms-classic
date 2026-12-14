/* Regression test: bscope_draw() leaves a snapshot of frame_surface, and
 * bscope_update_frame() must flush it before writing pixels directly.
 */
#include <X11/Xlib.h>
#include <gmodule.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"
#include "xmms/plugin.h"
#include "xmms/vis_frame.h"

#ifndef BLUR_SCOPE_PLUGIN_PATH
#define BLUR_SCOPE_PLUGIN_PATH \
	"../Visualization/blur_scope/.libs/libbscope.so"
#endif

#define BLUR_SCOPE_FRAMES 16
#define BLUR_SCOPE_PUMP_US 30000

static void disable_plugin(VisPlugin *vp)
{
	(void) vp;
}

static VisPlugin *load_plugin(GModule **module)
{
	typedef VisPlugin *(*InfoFunc)(void);
	gpointer symbol = NULL;
	InfoFunc info;

	*module = g_module_open(BLUR_SCOPE_PLUGIN_PATH, G_MODULE_BIND_LAZY);
	g_assert_nonnull(*module);
	g_assert_true(g_module_symbol(*module, "get_vplugin_info", &symbol));
	info = (InfoFunc) symbol;
	return info();
}

static void pump_main_loop(void)
{
	g_usleep(BLUR_SCOPE_PUMP_US);
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static Window wait_for_window(Display *display, const gchar *title,
			      guint attempts)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < attempts; attempt++)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window != None)
			break;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return window;
}

static void fill_pcm(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES], gint frame)
{
	gint i;

	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		pcm[0][i] = (gint16) (((i * 37) + (frame * 89)) % 1024 - 512);
		pcm[1][i] = pcm[0][i];
	}
}

/* Wait until the window contents differ from base, proving a draw ran. */
static gboolean wait_for_redraw(Display *display, Window window, XImage *base)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		XImage *current = test_grab_window(display, window);
		glong differing = test_count_pixel_diffs(base, current);

		XDestroyImage(current);
		if (differing > 0)
			return TRUE;
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return FALSE;
}

static void test_blur_scope_frames(void)
{
	gchar template[] = "/tmp/xmms-blur-scope-XXXXXX";
	gchar *runtime_directory;
	gchar *display_name = NULL;
	Display *display;
	GModule *module = NULL;
	VisPlugin *plugin;
	GPid xvfb = 0;
	Window window;
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint frame;
	gboolean gtk_ready;
	XImage *base;

	runtime_directory = g_mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	g_setenv("DISPLAY", display_name, TRUE);
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	gtk_ready = gtk_init_check();
	g_assert_true(gtk_ready);

	plugin = load_plugin(&module);
	g_assert_nonnull(plugin);
	g_assert_nonnull(plugin->init);
	g_assert_nonnull(plugin->cleanup);
	g_assert_nonnull(plugin->render_pcm);
	plugin->disable_plugin = disable_plugin;
	plugin->init();

	window = wait_for_window(display, "Blur scope", WINDOW_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	pump_main_loop();

	base = test_grab_window(display, window);
	fill_pcm(pcm, 0);
	plugin->render_pcm(pcm);
	g_assert_true(wait_for_redraw(display, window, base));
	XDestroyImage(base);

	for (frame = 1; frame < BLUR_SCOPE_FRAMES; frame++)
	{
		fill_pcm(pcm, frame);
		plugin->render_pcm(pcm);
		pump_main_loop();
	}

	window = wait_for_window(display, "Blur scope", WINDOW_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	plugin->cleanup();
	g_assert_cmpuint(wait_for_window(display, "Blur scope", 20), ==, None);

	XCloseDisplay(display);
	g_free(display_name);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/blur-scope/frames", test_blur_scope_frames);
	return g_test_run();
}
