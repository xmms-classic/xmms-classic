/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "prefs_equalizer.h"

#include "i18n.h"

/*
 * The Equalizer page owns the auto-load configuration that used to sit
 * in the player's "Configure Equalizer" window: the directory preset
 * file name and the preset file extension. Preset management is not a
 * setting and stays in the player's preset menu.
 */

#define EQ_DEFAULT_DIR_PRESET_FILE "dir_default.preset"
#define EQ_DEFAULT_PRESET_EXTENSION "preset"

struct PrefsEqualizer
{
	PrefsClient *client;
	GtkWidget *page;
	GtkWidget *default_entry;
	GtkWidget *extension_entry;
};

static void trim_leading_dots(gchar ** value)
{
	gchar *start;

	g_strstrip(*value);
	start = *value;
	while (*start == '.')
		start++;
	if (start != *value)
		memmove(*value, start, strlen(start) + 1);
}

static gchar *normalize_value(const gchar *text, const gchar *fallback)
{
	gchar *value = g_strdup(text ? text : "");

	trim_leading_dots(&value);
	if (!value[0])
	{
		g_free(value);
		value = g_strdup(fallback);
	}
	return value;
}

typedef struct
{
	PrefsEqualizer *equalizer;
	GCancellable *cancel;
	PrefsClientResultFunc done;
	gpointer data;
	gint step;
	gboolean ok;
	GError *first_error;
} EqualizerContext;

static void equalizer_context_clear(EqualizerContext *context)
{
	g_clear_object(&context->cancel);
	g_clear_error(&context->first_error);
	g_free(context);
}

static const gchar *entry_key(gint step)
{
	return step == 0 ? "eqpreset_default_file" : "eqpreset_extension";
}

static const gchar *entry_fallback(gint step)
{
	return step == 0 ? EQ_DEFAULT_DIR_PRESET_FILE :
			   EQ_DEFAULT_PRESET_EXTENSION;
}

static GtkWidget *entry_widget(PrefsEqualizer *equalizer, gint step)
{
	return step == 0 ? equalizer->default_entry :
			   equalizer->extension_entry;
}

static void equalizer_read_next(EqualizerContext *context);

static void equalizer_read_finish(EqualizerContext *context,
				  const GError *error)
{
	PrefsClientResultFunc done = context->done;
	gpointer data = context->data;

	equalizer_context_clear(context);
	done(error == NULL, error, data);
}

static void equalizer_read_ready(PrefsClient *client, const gchar *value,
				 const GError *error, gpointer data)
{
	EqualizerContext *context = data;
	PrefsEqualizer *equalizer = context->equalizer;
	const gchar *fallback = entry_fallback(context->step);
	gchar *normalized;
	GtkWidget *entry;
	(void) client;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		GError canceled = { PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_CANCELLED,
			"Request cancelled" };

		equalizer_read_finish(context, &canceled);
		return;
	}
	entry = entry_widget(equalizer, context->step);
	if (error && error->code != PREFS_CLIENT_ERROR_NOT_FOUND)
	{
		equalizer_read_finish(context, error);
		return;
	}
	if (error)
	{
		normalized = g_strdup(fallback);
		gtk_editable_set_text(GTK_EDITABLE(entry), fallback);
	}
	else
	{
		normalized = normalize_value(value, fallback);
		gtk_editable_set_text(GTK_EDITABLE(entry),
				      value && value[0] ? value : fallback);
	}
	prefs_client_config_baseline_set(equalizer->client, "xmms",
					 entry_key(context->step), normalized);
	g_free(normalized);
	context->step++;
	equalizer_read_next(context);
}

static void equalizer_read_next(EqualizerContext *context)
{
	if (context->step > 1)
	{
		equalizer_read_finish(context, NULL);
		return;
	}
	prefs_client_config_get_string_async(context->equalizer->client,
		"xmms", entry_key(context->step), context->cancel,
		equalizer_read_ready, context);
}

void prefs_equalizer_read_async(PrefsEqualizer *equalizer,
				GCancellable *cancellable,
				PrefsClientResultFunc callback, gpointer data)
{
	EqualizerContext *context = g_new0 (EqualizerContext, 1);

	context->equalizer = equalizer;
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->done = callback;
	context->data = data;
	context->ok = TRUE;
	equalizer_read_next(context);
}

static void equalizer_write_next(EqualizerContext *context);

static void equalizer_write_finish(EqualizerContext *context)
{
	PrefsClientResultFunc done = context->done;
	gpointer data = context->data;
	gboolean ok = context->ok && context->first_error == NULL;
	GError *error = context->first_error;

	context->first_error = NULL;
	equalizer_context_clear(context);
	done(ok, error, data);
	g_clear_error(&error);
}

static void equalizer_write_ready(PrefsClient *client, const GError *error,
				  gpointer data)
{
	EqualizerContext *context = data;
	PrefsEqualizer *equalizer = context->equalizer;
	GtkWidget *entry;
	(void) client;

	if (g_cancellable_is_cancelled(context->cancel))
	{
		GError canceled = { PREFS_CLIENT_ERROR, PREFS_CLIENT_ERROR_CANCELLED,
			"Request cancelled" };

		if (!context->first_error)
			context->first_error = g_error_copy(&canceled);
		context->ok = FALSE;
		equalizer_write_finish(context);
		return;
	}
	if (error)
	{
		context->ok = FALSE;
		if (!context->first_error)
			context->first_error = g_error_copy(error);
	}
	else
	{
		const gchar *fallback = entry_fallback(context->step);
		gchar *normalized = normalize_value(
			gtk_editable_get_text(GTK_EDITABLE(
				entry_widget(equalizer, context->step))),
			fallback);

		entry = entry_widget(equalizer, context->step);
		gtk_editable_set_text(GTK_EDITABLE(entry), normalized);
		g_free(normalized);
	}
	context->step++;
	equalizer_write_next(context);
}

static void equalizer_write_next(EqualizerContext *context)
{
	PrefsEqualizer *equalizer = context->equalizer;
	gint step = context->step;
	GtkWidget *entry;
	gchar *value;
	const gchar *fallback;

	if (step > 1)
	{
		equalizer_write_finish(context);
		return;
	}
	fallback = entry_fallback(step);
	entry = entry_widget(equalizer, step);
	value = normalize_value(gtk_editable_get_text(GTK_EDITABLE(entry)),
				fallback);
	prefs_client_config_set_string_async(equalizer->client, "xmms",
		entry_key(step), value, context->cancel,
		equalizer_write_ready, context);
	g_free(value);
}

void prefs_equalizer_write_async(PrefsEqualizer *equalizer,
				 GCancellable *cancellable,
				 PrefsClientResultFunc callback,
				 gpointer data)
{
	EqualizerContext *context = g_new0 (EqualizerContext, 1);

	context->equalizer = equalizer;
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	context->done = callback;
	context->data = data;
	context->ok = TRUE;
	equalizer_write_next(context);
}

static GtkWidget *entry_row(GtkWidget * grid, const gchar * label,
			    gint row, gint column, gint width)
{
	GtkWidget *box, *text, *entry;

	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	text = gtk_label_new(label);
	gtk_box_append(GTK_BOX(box), text);
	entry = gtk_entry_new();
	gtk_entry_set_max_length(GTK_ENTRY(entry), 40);
	gtk_widget_set_size_request(entry, 115, -1);
	gtk_box_append(GTK_BOX(box), entry);
	gtk_grid_attach(GTK_GRID(grid), box, column, row, width, 1);
	return entry;
}

GtkWidget *prefs_equalizer_page(PrefsEqualizer * equalizer)
{
	return equalizer->page;
}

PrefsEqualizer *prefs_equalizer_new(PrefsClient * client)
{
	PrefsEqualizer *equalizer;
	GtkWidget *vbox, *frame, *grid, *instructions;

	equalizer = g_new0(PrefsEqualizer, 1);
	equalizer->client = client;

	equalizer->page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(equalizer->page, 12);
	gtk_widget_set_margin_top(equalizer->page, 12);
	gtk_widget_set_margin_end(equalizer->page, 12);
	gtk_widget_set_margin_bottom(equalizer->page, 12);
	vbox = equalizer->page;

	frame = gtk_frame_new(_("Auto-load options"));
	gtk_box_append(GTK_BOX(vbox), frame);

	grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(grid), 10);
	gtk_widget_set_margin_start(grid, 5);
	gtk_widget_set_margin_end(grid, 5);
	gtk_widget_set_margin_top(grid, 5);
	gtk_widget_set_margin_bottom(grid, 5);
	gtk_frame_set_child(GTK_FRAME(frame), grid);

	equalizer->default_entry = entry_row(grid, _("Directory preset file:"),
					     0, 0, 1);
	equalizer->extension_entry = entry_row(grid,
					       _("Preset file extension:"),
					       0, 1, 1);

	instructions = gtk_label_new(_("If \"Auto\" is enabled on the "
				       "equalizer, XMMS will try to load an "
				       "equalizer preset for each track in "
				       "this order:\n"
				       "1: A preset file named after the "
				       "track plus the preset file "
				       "extension, in the track's "
				       "directory.\n"
				       "2: A directory preset file with the "
				       "name above, in the same "
				       "directory.\n"
				       "3: An auto preset saved under the "
				       "track's file name.\n"
				       "4: The Default preset."));
	gtk_label_set_xalign(GTK_LABEL(instructions), 0.0);
	gtk_label_set_wrap(GTK_LABEL(instructions), TRUE);
	gtk_box_append(GTK_BOX(vbox), instructions);

	return equalizer;
}
