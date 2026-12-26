#ifndef TEST_CTRLSERVER_DISPATCH_H
#define TEST_CTRLSERVER_DISPATCH_H

#include <glib.h>
#include <sys/un.h>

#include "test-ctrlserver-support.h"
#include "../xmms/control_dispatch.h"
#include "../xmms/control_reactor.h"

typedef struct
{
	XmmsCtrlReactor *reactor;
	XmmsCtrlRegistry *registry;
	XmmsCtrlBackend backend;
	FakeBackend fake;
	struct sockaddr_un address;
	gint listen_fd;
	gint slow_sndbuf;
	GThread *reader_thread;
	GThread *owner_thread;
	GMutex lock;
	GCond cond;
	gboolean stop;
	gboolean freeze;
	guint freeze_at;
	gboolean drain_requested;
	guint drains;
	guint served;
	guint actions;
	gboolean block_actions;
	gboolean entered;
	guint16 last_command;
	gchar *last_payload;
	GThread *action_thread;
	volatile gint reader_stop;
} CtrlDispatchHarness;

void ctrl_dispatch_harness_start(CtrlDispatchHarness *harness);
void ctrl_dispatch_harness_stop(CtrlDispatchHarness *harness);
void ctrl_dispatch_harness_drain(CtrlDispatchHarness *harness);
void ctrl_dispatch_harness_freeze_after(CtrlDispatchHarness *harness,
					guint served);
void ctrl_dispatch_harness_unfreeze(CtrlDispatchHarness *harness);
void ctrl_dispatch_harness_block(CtrlDispatchHarness *harness, gboolean block);
gboolean ctrl_dispatch_harness_wait_drained(CtrlDispatchHarness *harness,
					    guint drains, gint timeout_ms);
gboolean ctrl_dispatch_harness_wait_served(CtrlDispatchHarness *harness,
					   guint served, gint timeout_ms);
gboolean ctrl_dispatch_harness_wait_entered(CtrlDispatchHarness *harness,
					    gint timeout_ms);
guint ctrl_dispatch_harness_drains(CtrlDispatchHarness *harness);
guint ctrl_dispatch_harness_actions(CtrlDispatchHarness *harness);
guint16 ctrl_dispatch_harness_last_command(CtrlDispatchHarness *harness);
const gchar *ctrl_dispatch_harness_last_payload(CtrlDispatchHarness *harness);
gboolean ctrl_dispatch_harness_action_on_reader(CtrlDispatchHarness *harness);

#endif
