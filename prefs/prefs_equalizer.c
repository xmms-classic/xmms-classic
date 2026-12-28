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

#include <stddef.h>

#include "prefs_async_state.h"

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
	const gchar *key;
	const gchar *fallback;
	gsize widget_offset;
} EqualizerField;

typedef struct
{
	PrefsEqualizer *equalizer;
	PrefsAsyncState state;
	guint step;
} EqualizerContext;

static const EqualizerField equalizer_fields[] = {
	{ "eqpreset_default_file", EQ_DEFAULT_DIR_PRESET_FILE,
	  offsetof(PrefsEqualizer, default_entry) },
	{ "eqpreset_extension", EQ_DEFAULT_PRESET_EXTENSION,
	  offsetof(PrefsEqualizer, extension_entry) },
};

static const EqualizerField *equalizer_field(EqualizerContext *context)
{
	if (context->step >= G_N_ELEMENTS(equalizer_fields))
		return NULL;
	return &equalizer_fields[context->step];
}

static GtkWidget *equalizer_widget(PrefsEqualizer *equalizer,
				   const EqualizerField *field)
{
	return *(GtkWidget **) ((guint8 *) equalizer + field->widget_offset);
}

static void equalizer_context_free(EqualizerContext *context)
{
	prefs_async_state_clear(&context->state);
	g_free(context);
}

typedef struct
{
	PrefsEqualizer *equalizer;
	PrefsAsyncState state;
} EqualizerReadContext;

void prefs_equalizer_collect_keys(PrefsEqualizer *equalizer, GPtrArray *keys)
{
	guint i;

	(void) equalizer;
	for (i = 0; i < G_N_ELEMENTS(equalizer_fields); i++)
		g_ptr_array_add(keys, (gpointer) equalizer_fields[i].key);
}

void prefs_equalizer_apply_snapshot(PrefsEqualizer *equalizer,
				    GHashTable *values)
{
	guint i;

	for (i = 0; i < G_N_ELEMENTS(equalizer_fields); i++)
	{
		const EqualizerField *field = &equalizer_fields[i];
		GtkWidget *entry = equalizer_widget(equalizer, field);
		const gchar *value = values ?
			g_hash_table_lookup(values, field->key) : NULL;
		gchar *normalized;

		if (!value)
		{
			normalized = g_strdup(field->fallback);
			gtk_editable_set_text(GTK_EDITABLE(entry),
					      field->fallback);
		}
		else
		{
			normalized = normalize_value(value, field->fallback);
			gtk_editable_set_text(GTK_EDITABLE(entry),
					      value[0] ? value :
							  field->fallback);
		}
		prefs_client_config_baseline_set(equalizer->client, "xmms",
						 field->key, normalized);
		g_free(normalized);
	}
}

static void equalizer_read_finish(EqualizerReadContext *context,
				  const GError *error)
{
	PrefsClientResultFunc done = context->state.done;
	gpointer data = context->state.data;

	prefs_async_state_clear(&context->state);
	g_free(context);
	done(error == NULL, error, data);
}

static void equalizer_snapshot_ready(PrefsClient *client, GHashTable *values,
				     const GError *error, gpointer data)
{
	EqualizerReadContext *context = data;
	const GError *failure;
	(void) client;

	if (error && error->code != PREFS_CLIENT_ERROR_NOT_FOUND)
	{
		equalizer_read_finish(context,
				      prefs_async_state_failure(&context->state,
								error));
		return;
	}
	failure = prefs_async_state_failure(&context->state, NULL);
	if (!failure)
		prefs_equalizer_apply_snapshot(context->equalizer,
					       error ? NULL : values);
	equalizer_read_finish(context, failure);
}

void prefs_equalizer_read_async(PrefsEqualizer *equalizer,
				GCancellable *cancellable,
				PrefsClientResultFunc callback, gpointer data)
{
	EqualizerReadContext *context;
	GPtrArray *keys;
	guint i;

	if (!equalizer || !callback)
		return;
	context = g_new0(EqualizerReadContext, 1);
	context->equalizer = equalizer;
	prefs_async_state_init(&context->state, cancellable, callback, data);
	keys = g_ptr_array_new();
	prefs_equalizer_collect_keys(equalizer, keys);
	{
		const gchar **key_values = g_new0(const gchar *, keys->len);

		for (i = 0; i < keys->len; i++)
			key_values[i] = g_ptr_array_index(keys, i);
		prefs_client_config_snapshot_async(equalizer->client, "xmms",
						   key_values, keys->len,
						   cancellable,
						   equalizer_snapshot_ready,
						   context);
		g_free(key_values);
	}
	g_ptr_array_free(keys, TRUE);
}

static void equalizer_write_next(EqualizerContext *context);

static void equalizer_write_finish(EqualizerContext *context)
{
	PrefsClientResultFunc done = context->state.done;
	gpointer data = context->state.data;
	GError *error = NULL;
	gboolean ok;

	ok = prefs_async_state_take_result(&context->state, &error);
	equalizer_context_free(context);
	done(ok, error, data);
	g_clear_error(&error);
}

static void equalizer_write_ready(PrefsClient *client, const GError *error,
				  gpointer data)
{
	EqualizerContext *context = data;
	PrefsEqualizer *equalizer = context->equalizer;
	const EqualizerField *field = equalizer_field(context);
	GtkWidget *entry;
	(void) client;

	if (prefs_async_state_cancelled(&context->state))
	{
		prefs_async_state_record(&context->state,
					 prefs_async_cancelled_error());
		equalizer_write_finish(context);
		return;
	}
	prefs_async_state_record(&context->state, error);
	if (!error)
	{
		gchar *normalized = normalize_value(
			gtk_editable_get_text(GTK_EDITABLE(
				equalizer_widget(equalizer, field))),
			field->fallback);

		entry = equalizer_widget(equalizer, field);
		gtk_editable_set_text(GTK_EDITABLE(entry), normalized);
		g_free(normalized);
	}
	context->step++;
	equalizer_write_next(context);
}

static void equalizer_write_next(EqualizerContext *context)
{
	PrefsEqualizer *equalizer = context->equalizer;
	const EqualizerField *field = equalizer_field(context);
	GtkWidget *entry;
	gchar *value;

	if (!field)
	{
		equalizer_write_finish(context);
		return;
	}
	entry = equalizer_widget(equalizer, field);
	value = normalize_value(gtk_editable_get_text(GTK_EDITABLE(entry)),
				field->fallback);
	prefs_client_config_set_string_async(equalizer->client, "xmms",
		field->key, value, context->state.cancel,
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
	prefs_async_state_init(&context->state, cancellable, callback, data);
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
