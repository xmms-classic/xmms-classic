#ifndef KEYBOARD_SHORTCUTS_CONTROL_TEST_H
#define KEYBOARD_SHORTCUTS_CONTROL_TEST_H

typedef struct
{
	const gchar *runtime_directory;
	gint stop;
	gint sent;
}
ControlFlood;

static gint flood_connect(const gchar *runtime_directory)
{
	struct sockaddr_un addr;
	gint fd;

	memset(&addr, 0, sizeof (addr));
	addr.sun_family = AF_UNIX;
	g_snprintf(addr.sun_path, sizeof (addr.sun_path), "%s/xmms_%s.0",
		   runtime_directory, g_get_user_name());
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	if (fd < 0)
		return -1;
	if (connect(fd, (struct sockaddr *) &addr, sizeof (addr)) != 0)
	{
		close(fd);
		return -1;
	}
	return fd;
}

static gpointer control_flood_main(gpointer data)
{
	ControlFlood *flood = data;
	guint32 volume[2] = { 50, 50 };

	while (!g_atomic_int_get(&flood->stop))
	{
		ServerPktHeader hdr;
		struct pollfd pfd;
		gpointer reply = NULL;
		gboolean ok = FALSE;
		gint fd = flood_connect(flood->runtime_directory);

		if (fd < 0)
		{
			g_usleep(1000);
			continue;
		}
		if (!xmms_ctrl_send_request(fd, CMD_SET_VOLUME, volume,
					    sizeof (volume)))
		{
			close(fd);
			break;
		}
		pfd.fd = fd;
		pfd.events = POLLIN;
		pfd.revents = 0;
		if (poll(&pfd, 1, 1000) > 0 &&
		    xmms_ctrl_recv_reply(fd, &hdr, &reply))
			ok = TRUE;
		g_free(reply);
		close(fd);
		if (!ok)
		{
			if (g_atomic_int_get(&flood->stop))
				break;
			g_usleep(1000);
			continue;
		}
		g_atomic_int_inc(&flood->sent);
	}
	return NULL;
}

static void test_input_stays_fair_during_control_flood(void)
{
	gchar *runtime_directory;
	GError *error = NULL;
	GPid child;
	Display *display;
	Window main_window, preferences_window = None;
	ControlFlood flood;
	GThread *thread;
	gboolean exited = FALSE;
	gint status = 0, sent;
	gint64 deadline;

	runtime_directory = g_dir_make_tmp("xmms-keyboard-shortcuts-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	child = spawn_xmms(runtime_directory, FALSE);
	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	XSetErrorHandler(record_x_error);
	main_window = wait_for_window(display, "XMMS");
	g_assert_cmpuint(main_window, !=, None);
	flood.runtime_directory = runtime_directory;
	flood.stop = 0;
	flood.sent = 0;
	thread = g_thread_new("control-flood", control_flood_main, &flood);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while ((sent = g_atomic_int_get(&flood.sent)) < 5 &&
	       g_get_monotonic_time() < deadline)
		g_usleep(1000);
	g_assert_cmpint(sent, >=, 5);
	send_key(display, main_window, XK_p, ControlMask);
	preferences_window = wait_for_window(display, "Preferences");
	send_key(display, main_window, XK_q, ControlMask);
	exited = wait_for_child(child, &status);
	g_atomic_int_set(&flood.stop, 1);
	g_thread_join(thread);
	stop_child(child, &status, &exited);
	g_spawn_close_pid(child);
	XCloseDisplay(display);
	g_assert_cmpint(unexpected_x_error, ==, 0);
	g_assert_cmpuint(preferences_window, !=, None);
	g_assert_cmpint(flood.sent, >, 0);
	g_assert_true(exited);
	remove_tree(runtime_directory);
	g_free(runtime_directory);
}

#endif
