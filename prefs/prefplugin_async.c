#include "prefplugin_private.h"

#include "i18n.h"

void prefplugin_page_start_reload(PrefPluginPage *page);

typedef enum
{
	REQUEST_RELOAD,
	REQUEST_ACTION,
	REQUEST_CONFIGURE,
	REQUEST_ABOUT,
	REQUEST_COMMIT
} RequestKind;

typedef struct
{
	PrefPluginPage *page;
	GCancellable *cancel;
	RequestKind kind;
	gint index;
	PrefPluginCommitDone commit_done;
	gpointer commit_data;
} PageRequest;


static void page_request_free(PageRequest *request)
{
	g_clear_object(&request->cancel);
	g_free(request);
}

static void page_show_error(PrefPluginPage *page, const gchar *message)
{
	if (page->ops->error)
		page->ops->error(message ? message :
				 "The plugin action failed.");
}

static void commit_ready(gboolean ok, const gchar *message, gpointer data)
{
	PageRequest *request = data;
	PrefPluginCommitDone done = request->commit_done;
	gpointer done_data = request->commit_data;
	PrefPluginPage *page;
	gboolean canceled;

	canceled = g_cancellable_is_cancelled(request->cancel);
	if (!canceled && request->page)
	{
		page = request->page;
		if (ok)
			page->baseline = request->index;
		prefplugin_page_update_status(page);
	}
	(void) message;
	page_request_free(request);
	if (done)
		done(canceled ? FALSE : ok, done_data);
}

typedef struct
{
	PrefPluginPage *page;
	GCancellable *cancel;
	guint pending;
	gboolean failed;
	gchar *message;
} ReloadBatch;

static void reload_source_ready(gboolean ok, const gchar *message,
				gpointer data)
{
	ReloadBatch *batch = data;
	PrefPluginPage *page;
	gboolean canceled;

	if (!ok && !batch->failed)
	{
		batch->failed = TRUE;
		batch->message = g_strdup(message);
	}
	batch->pending--;
	if (batch->pending > 0)
		return;
	canceled = g_cancellable_is_cancelled(batch->cancel);
	if (!canceled)
	{
		page = batch->page;
		page->poll_in_flight = FALSE;
		if (page->poll_cancel == batch->cancel)
			g_clear_object(&page->poll_cancel);
		if (batch->failed)
			page_show_error(page, batch->message);
		else
			prefplugin_page_refresh(page);
	}
	g_clear_object(&batch->cancel);
	g_free(batch->message);
	g_free(batch);
}

static void action_ready(gboolean ok, const gchar *message, gpointer data)
{
	PageRequest *request = data;
	PrefPluginPage *page;
	gboolean canceled = g_cancellable_is_cancelled(request->cancel);

	if (!canceled)
	{
		page = request->page;
		if (!ok)
			page_show_error(page, message);
		if (request->kind == REQUEST_ACTION)
			prefplugin_page_refresh(page);
		else
			prefplugin_page_update_status(page);
	}
	page_request_free(request);
}

static gboolean page_has_async_reload(PrefPluginPage *page)
{
	guint i;

	for (i = 0; i < page->n_sources; i++)
		if (page->sources[i]->reload_async)
			return TRUE;
	return FALSE;
}
static void reload_sync_sources(PrefPluginPage *page)
{
	guint i;

	for (i = 0; i < page->n_sources; i++)
	{
		const PrefPluginOps *ops = page->sources[i];

		if (!ops->reload_async && ops->reload)
			ops->reload();
	}
}
static gboolean poll_timeout(gpointer data)
{
	PrefPluginPage *page = data;

	if (page_has_async_reload(page))
	{
		prefplugin_page_start_reload(page);
		return G_SOURCE_CONTINUE;
	}
	reload_sync_sources(page);
	prefplugin_page_refresh(page);
	return G_SOURCE_CONTINUE;
}
void prefplugin_page_poll_stop(PrefPluginPage *page)
{
	if (page->poll_source)
	{
		g_source_remove(page->poll_source);
		page->poll_source = 0;
	}
	if (page->poll_cancel)
		g_cancellable_cancel(page->poll_cancel);
	g_clear_object(&page->poll_cancel);
	page->poll_in_flight = FALSE;
}
static void prefplugin_page_poll_start(PrefPluginPage *page)
{
	if (page->poll_source || !page->visible || !page->poll_enabled)
		return;
	page->poll_source = g_timeout_add(page->poll_interval_ms, poll_timeout,
					  page);
}
void prefplugin_page_set_visible(PrefPluginPage *page, gboolean visible)
{
	if (page->visible == visible)
		return;
	page->visible = visible;
	if (visible)
		prefplugin_page_poll_start(page);
	else
		prefplugin_page_poll_stop(page);
}
void prefplugin_page_set_poll_interval(PrefPluginPage *page, guint interval_ms)
{
	gboolean running = page->poll_source != 0;
	page->poll_interval_ms = interval_ms;
	if (running)
	{
		prefplugin_page_poll_stop(page);
		prefplugin_page_poll_start(page);
	}
}
void prefplugin_page_set_poll_enabled(PrefPluginPage *page, gboolean enabled)
{
	if (page->poll_enabled == enabled)
		return;
	page->poll_enabled = enabled;
	if (enabled)
		prefplugin_page_poll_start(page);
	else
		prefplugin_page_poll_stop(page);
}
void prefplugin_page_commit_async(PrefPluginPage *page,
				  PrefPluginCommitDone done, gpointer data)
{
	PageRequest *request;
	gboolean ok;

	if (!page->ops->deferred_commit || page->selected < 0 ||
	    page->selected == page->baseline || !page->ops->commit_async)
	{
		if (page->ops->deferred_commit && page->selected >= 0 &&
		    page->selected != page->baseline &&
		    !page->ops->commit_async)
		{
			ok = prefplugin_page_commit(page);
			done(ok, data);
			return;
		}
		done(TRUE, data);
		return;
	}
	request = g_new0 (PageRequest, 1);
	request->page = page;
	request->cancel = g_object_ref(page->life_cancel);
	request->kind = REQUEST_COMMIT;
	request->index = page->selected;
	request->commit_done = done;
	request->commit_data = data;
	page->ops->commit_async(page->selected, commit_ready, request,
				page->life_cancel);
}

void prefplugin_page_start_reload(PrefPluginPage *page)
{
	ReloadBatch *batch;
	guint pending = 0;
	guint i;

	if (page->poll_in_flight)
		return;
	for (i = 0; i < page->n_sources; i++)
		if (page->sources[i]->reload_async)
			pending++;
	if (!pending)
		return;
	reload_sync_sources(page);
	if (!page->poll_cancel)
		page->poll_cancel = g_cancellable_new();
	batch = g_new0(ReloadBatch, 1);
	batch->page = page;
	batch->cancel = g_object_ref(page->poll_cancel);
	batch->pending = pending;
	page->poll_in_flight = TRUE;
	for (i = 0; i < page->n_sources; i++)
	{
		const PrefPluginOps *ops = page->sources[i];

		if (ops->reload_async)
			ops->reload_async(reload_source_ready, batch,
					  page->poll_cancel);
	}
}

void prefplugin_page_start_set_enabled(PrefPluginPage *page, gint index,
				       gboolean enabled)
{
	const PrefPluginOps *ops;
	PageRequest *request;
	gint local;

	ops = prefplugin_page_source_for_index(page, index, &local);
	if (!ops || !ops->set_enabled_async)
		return;
	request = g_new0 (PageRequest, 1);
	request->page = page;
	request->cancel = g_object_ref(page->life_cancel);
	request->kind = REQUEST_ACTION;
	ops->set_enabled_async(local, enabled, action_ready, request,
			       page->life_cancel);
}

void prefplugin_page_start_configure(PrefPluginPage *page, gint index)
{
	const PrefPluginOps *ops;
	PageRequest *request;
	gint local;

	ops = prefplugin_page_source_for_index(page, index, &local);
	if (!ops || !ops->configure_async)
		return;
	request = g_new0 (PageRequest, 1);
	request->page = page;
	request->cancel = g_object_ref(page->life_cancel);
	request->kind = REQUEST_CONFIGURE;
	ops->configure_async(local, action_ready, request, page->life_cancel);
}

void prefplugin_page_start_about(PrefPluginPage *page, gint index)
{
	const PrefPluginOps *ops;
	PageRequest *request;
	gint local;

	ops = prefplugin_page_source_for_index(page, index, &local);
	if (!ops || !ops->about_async)
		return;
	request = g_new0 (PageRequest, 1);
	request->page = page;
	request->cancel = g_object_ref(page->life_cancel);
	request->kind = REQUEST_ABOUT;
	ops->about_async(local, action_ready, request, page->life_cancel);
}
