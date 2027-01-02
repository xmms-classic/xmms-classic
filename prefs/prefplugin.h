#ifndef PREFPLUGIN_H
#define PREFPLUGIN_H

#include <gio/gio.h>
#include <gtk/gtk.h>

typedef enum {
	PREF_PLUGIN_INPUT,
	PREF_PLUGIN_OUTPUT,
	PREF_PLUGIN_GENERAL,
	PREF_PLUGIN_VIS,
	PREF_PLUGIN_EFFECT,
	PREF_PLUGIN_VIS_CLIENT
} PrefPluginKind;

typedef enum {
	PREF_CONTAINER_LIST,
	PREF_CONTAINER_DROPDOWN
} PrefPluginContainer;

typedef enum {
	PREF_MARK_NONE,
	PREF_MARK_ENABLED,
	PREF_MARK_DISABLED
} PrefPluginMarker;

typedef void (*PrefPluginAsyncDone)(gboolean ok, const gchar *message,
				    gpointer data);
typedef void (*PrefPluginCommitDone)(gboolean ok, gpointer data);

typedef struct {
	const char *frame_title;
	const char *type_label;
	const char *type_tooltip;
	gint list_spacing;
	gint list_height;
	PrefPluginContainer container;
	PrefPluginMarker marker;
	gboolean has_enable;
	gboolean deferred_commit;
	gboolean external_actions;
	GList *(*list)(void);
	void (*reload)(void);
	gchar *(*description)(gpointer plugin);
	gboolean (*has_configure)(gpointer plugin);
	gboolean (*has_about)(gpointer plugin);
	gboolean (*enabled)(gint index);
	void (*set_enabled)(gint index, gboolean on);
	void (*configure)(gint index);
	void (*about)(gint index);
	gint (*current)(void);
	gboolean (*commit)(gint index);
	void (*reload_async)(PrefPluginAsyncDone done, gpointer data,
			     GCancellable *cancel);
	void (*set_enabled_async)(gint index, gboolean on,
				  PrefPluginAsyncDone done, gpointer data,
				  GCancellable *cancel);
	void (*configure_async)(gint index, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel);
	void (*about_async)(gint index, PrefPluginAsyncDone done,
			    gpointer data, GCancellable *cancel);
	void (*commit_async)(gint index, PrefPluginAsyncDone done,
			     gpointer data, GCancellable *cancel);
	gchar *(*status)(void);
	void (*error)(const gchar *message);
} PrefPluginOps;

typedef struct PrefPluginPage PrefPluginPage;

const PrefPluginOps *prefplugin_ops(PrefPluginKind kind);
PrefPluginPage *prefplugin_page_new(const PrefPluginOps *ops);
PrefPluginPage *prefplugin_page_new_sources(
	const PrefPluginOps *const *sources, guint n_sources);
GtkWidget *prefplugin_page_widget(PrefPluginPage *page);
void prefplugin_page_refresh(PrefPluginPage *page);
void prefplugin_page_set_visible(PrefPluginPage *page, gboolean visible);
void prefplugin_page_set_poll_interval(PrefPluginPage *page, guint interval_ms);
void prefplugin_page_set_poll_enabled(PrefPluginPage *page, gboolean enabled);
gboolean prefplugin_page_commit(PrefPluginPage *page);
void prefplugin_page_commit_async(PrefPluginPage *page,
				  PrefPluginCommitDone done, gpointer data);
gint prefplugin_page_selected(PrefPluginPage *page);
void prefplugin_page_set_selection_changed(
	PrefPluginPage *page,
	void (*callback)(PrefPluginPage *page, gpointer data),
	gpointer data);
void prefplugin_page_clear_selection(PrefPluginPage *page);
gboolean prefplugin_page_can_configure(PrefPluginPage *page);
gboolean prefplugin_page_can_about(PrefPluginPage *page);
void prefplugin_page_configure_selected(PrefPluginPage *page);
void prefplugin_page_about_selected(PrefPluginPage *page);
void prefplugin_page_append_footer(PrefPluginPage *page, GtkWidget *footer);

#endif
