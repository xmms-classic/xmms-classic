/*  XMMS - Cross-platform multimedia player
 *
 *  Control-backend glue for vis host plugins: toggling one launches or
 *  terminates its vis client host through the lifecycle manager, and an
 *  interactive enable whose host dies right after spawning is reported
 *  once through a house dialog. Kept out of control_backend.c so the
 *  protocol dispatch file stays within the file-length guard.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_host_control.h"

#include <string.h>
#include <sys/wait.h>

#include "i18n.h"
#include "libxmms/util.h"
#include "control_backend.h"
#include "vis_host_lifecycle.h"
#include "vis_host_plugins.h"

static const gchar *module_basename(const gchar *path)
{
	const gchar *slash;

	if (!path)
		return "";
	slash = strrchr(path, '/');
	return slash ? slash + 1 : path;
}

static const gchar *description_for(const gchar *module_path)
{
	GList *node;

	for (node = vis_host_plugins_list(); node; node = node->next)
	{
		VisHostPluginEntry *entry = node->data;

		if (!strcmp(entry->path, module_path))
			return entry->description;
	}
	return module_basename(module_path);
}

/* An interactive enable whose host died right after spawning failed to
 * start (no display, session gone): say why, once, and leave it off. */
static void report_vis_client_exit(const gchar *module_path, gint status)
{
	gchar *text;

	if (WIFSIGNALED(status))
		text = g_strdup_printf(
			_("Unable to start %s: it was terminated by signal %d."),
			description_for(module_path), WTERMSIG(status));
	else
		text = g_strdup_printf(
			_("Unable to start %s: it exited with status %d."),
			description_for(module_path),
			WIFEXITED(status) ? WEXITSTATUS(status) : status);
	xmms_show_message(_("Visualization error"), text, _("OK"), FALSE,
			  NULL, NULL);
	g_free(text);
}

gboolean vis_host_control_set_enabled(const gchar *identity, gboolean enabled)
{
	VisHostPluginEntry *entry;
	GError *error = NULL;
	gchar *text;

	entry = vis_host_plugins_find_identity(identity);
	if (!entry)
		return FALSE;
	if (enabled == vis_host_lifecycle_enabled(entry->path))
		return TRUE;
	if (enabled && !vis_host_lifecycle_enable(entry->path, &error))
	{
		text = g_strdup_printf(_("Unable to start %s: %s"),
				       entry->description, error->message);
		xmms_show_message(_("Visualization error"), text, _("OK"),
				  FALSE, NULL, NULL);
		g_free(text);
		g_error_free(error);
		return FALSE;
	}
	if (!enabled)
		vis_host_lifecycle_disable(entry->path);
	/* The lifecycle persists its own key, not save_config. */
	return TRUE;
}

static gboolean show_plugin_dialog(const gchar *identity, gboolean about)
{
	VisHostPluginEntry *entry;
	GError *error = NULL;
	gchar *text;

	entry = vis_host_plugins_find_identity(identity);
	if (!entry || (about ? !entry->aboutable : !entry->configurable))
		return FALSE;
	if (vis_host_lifecycle_show_dialog(entry->path, about, &error))
		return TRUE;
	text = g_strdup_printf(_("Unable to open %s: %s"),
			       entry->description, error->message);
	xmms_show_message(_("Visualization error"), text, _("OK"), FALSE,
			  NULL, NULL);
	g_free(text);
	g_error_free(error);
	return FALSE;
}

gboolean vis_host_control_configure(const gchar *identity)
{
	return show_plugin_dialog(identity, FALSE);
}

gboolean vis_host_control_about(const gchar *identity)
{
	return show_plugin_dialog(identity, TRUE);
}

static void vis_host_changed(const gchar *module_path, gboolean enabled)
{
	(void) module_path;
	(void) enabled;
	ctrlsocket_backend_plugins_changed();
}

void vis_host_control_init(void)
{
	vis_host_lifecycle_set_exit_report_func(report_vis_client_exit);
	vis_host_lifecycle_set_change_func(vis_host_changed);
}

void vis_host_control_shutdown(void)
{
	vis_host_lifecycle_set_change_func(NULL);
	vis_host_lifecycle_set_exit_report_func(NULL);
}
