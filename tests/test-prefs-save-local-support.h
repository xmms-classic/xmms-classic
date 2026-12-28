#ifndef XMMS_TEST_PREFS_SAVE_LOCAL_SUPPORT_H
#define XMMS_TEST_PREFS_SAVE_LOCAL_SUPPORT_H

#include <gtk/gtk.h>

#include "../libxmms/ctrlproto.h"
#include "../prefs/prefs_client.h"
#include "../prefs/prefs_window.h"
#include "prefs-fake-server.h"

typedef struct
{
	gboolean done;
	gboolean ok;
} LoadState;

extern PrefsFakeServer server;
extern const gint test_session;
extern gint message_calls;
extern gchar *last_message;
extern gint request_target;
extern gint enable_target;

void reset_messages(void);
void reset_reconcile_server_state(void);
void track_destroy(GtkWidget *widget, gpointer data);
PrefsClient *connect_client(void);
GtkWidget *find_button(GtkWidget *root, const char *label);
GtkWidget *find_check_button(GtkWidget *root, const char *label);
GtkWidget *find_widget(GtkWidget *root, GType type, guint index);
GtkWidget *stack_page(PrefsWindow *window, const gchar *name);
void load_done(gboolean ok, const GError *error, gpointer data);
gboolean pump_until(gboolean (*predicate)(gpointer), gpointer data);
gboolean load_ready(gpointer data);
gboolean destroyed_ready(gpointer data);
PrefsWindow *build_window(PrefsClient *client, gboolean *destroyed);
void wait_apply(PrefsWindow *window);
gint server_enable_calls(void);
gint server_request_started(void);
gboolean request_started_reached(gpointer data);
gboolean message_ready(gpointer data);
gboolean enable_reached(gpointer data);
void set_entry(GtkWidget *root, guint index, const gchar *text);
void click(PrefsWindow *window, const char *label);

void test_slow_initial_reads_keep_gtk_usable(void);
void test_slow_apply_close_cancels_late_reply(void);
void test_plugin_toggle_failure_is_explicit(void);
void test_slow_plugin_action_close_cancels(void);
void test_initial_load_guards_and_cancels(void);
void test_startup_failure_shows_error_keeps_page_insensitive(void);
void test_options_conflict_refreshes_ui(void);
void test_equalizer_conflict_refreshes_ui(void);
void register_prefs_save_reconcile_tests(void);

#endif
