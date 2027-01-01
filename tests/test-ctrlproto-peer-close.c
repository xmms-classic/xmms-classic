#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "../libxmms/ctrlproto.h"
#include "ctrlproto-test-support.h"

static gsize read_exact(int fd, void *buf, size_t length)
{
	gsize done = 0;
	ssize_t got;

	while (done < length)
	{
		got = read(fd, (char *)buf + done, length - done);
		if (got <= 0)
			break;
		done += got;
	}
	return done;
}

static void test_write_all_tolerates_peer_close_quietly(void)
{
	unsigned char byte = 0;
	int sv[2];

	ctrlproto_open_pair(sv);
	close(sv[1]);
	sv[1] = -1;
	/* Cancellation-aware callers treat a closed peer as an expected
	   disconnect: the write fails without a fatal warning. */
	g_assert_cmpint(xmms_ctrl_write_all_tolerate_peer_close(
				sv[0], &byte, sizeof (byte)), ==, -1);
	close(sv[0]);
}

static void test_write_all_warns_on_peer_close(void)
{
	if (g_test_subprocess())
	{
		unsigned char byte = 0;
		int sv[2];

		signal(SIGPIPE, SIG_IGN);
		ctrlproto_open_pair(sv);
		close(sv[1]);
		sv[1] = -1;
		/* The default writer keeps peer closure visible as a warning. */
		xmms_ctrl_write_all(sv[0], &byte, sizeof (byte));
		close(sv[0]);
		return;
	}
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_failed();
	g_test_trap_assert_stderr("*xmms_ctrl_write_all()*");
}

static void test_reply_after_peer_close_fails_quietly(void)
{
	const unsigned char payload[] = { 0x10, 0x20, 0x30 };
	unsigned char echoed[sizeof (payload)];
	int sv[2];

	ctrlproto_open_pair(sv);
	/* Normal reply still delivers. */
	g_assert_true(xmms_ctrl_send_reply(sv[0], payload, sizeof (payload)));
	g_assert_cmpuint(read_exact(sv[1], echoed, sizeof (echoed)), ==,
			 sizeof (echoed));
	close(sv[1]);
	sv[1] = -1;
	/* Late reply after the peer closed: failure, but no warning. */
	g_assert_false(xmms_ctrl_send_reply(sv[0], payload,
					    sizeof (payload)));
	close(sv[0]);
}

static void test_write_all_warns_on_real_failure(void)
{
	if (g_test_subprocess())
	{
		unsigned char byte = 0;
		int fds[2];
		int pipe_rc = pipe(fds);

		g_assert_cmpint(pipe_rc, ==, 0);
		/* The read end rejects writes with EBADF: a real transport
		   failure that must stay visible. */
		xmms_ctrl_write_all(fds[0], &byte, sizeof (byte));
		close(fds[0]);
		close(fds[1]);
		return;
	}
	g_test_trap_subprocess(NULL, 0, 0);
	g_test_trap_assert_failed();
	g_test_trap_assert_stderr("*xmms_ctrl_write_all()*");
}

void register_ctrlproto_peer_close_tests(void);
void register_ctrlproto_peer_close_tests(void)
{
	g_test_add_func("/ctrlproto/write-all-tolerates-peer-close-quietly",
			test_write_all_tolerates_peer_close_quietly);
	g_test_add_func("/ctrlproto/write-all-warns-on-peer-close",
			test_write_all_warns_on_peer_close);
	g_test_add_func("/ctrlproto/reply-after-peer-close-fails-quietly",
			test_reply_after_peer_close_fails_quietly);
	g_test_add_func("/ctrlproto/write-all-warns-on-real-failure",
			test_write_all_warns_on_real_failure);
}
