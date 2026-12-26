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

static gboolean read_entry(PrefsEqualizer * equalizer, const gchar * key,
			   GtkWidget * entry, const gchar * fallback)
{
	gchar *text = NULL;
	gchar *normalized;
	gboolean ok;

	ok = prefs_client_config_get_string(equalizer->client, "xmms", key,
					    &text);
	if (!ok)
	{
		normalized = g_strdup(fallback);
		gtk_editable_set_text(GTK_EDITABLE(entry), fallback);
		prefs_client_config_baseline_set(equalizer->client, "xmms",
						 key, normalized, FALSE);
		g_free(normalized);
		g_free(text);
		return FALSE;
	}
	normalized = normalize_value(text, fallback);
	gtk_editable_set_text(GTK_EDITABLE(entry),
			      text && text[0] ? text : fallback);
	prefs_client_config_baseline_set(equalizer->client, "xmms", key,
					 normalized, TRUE);
	g_free(normalized);
	g_free(text);
	return TRUE;
}

gboolean prefs_equalizer_read(PrefsEqualizer * equalizer)
{
	g_return_val_if_fail(equalizer != NULL, FALSE);

	read_entry(equalizer, "eqpreset_default_file",
		   equalizer->default_entry, EQ_DEFAULT_DIR_PRESET_FILE);
	read_entry(equalizer, "eqpreset_extension",
		   equalizer->extension_entry, EQ_DEFAULT_PRESET_EXTENSION);
	return TRUE;
}

gboolean prefs_equalizer_write(PrefsEqualizer * equalizer)
{
	gchar *default_value;
	gchar *extension_value;
	gboolean default_ok;
	gboolean extension_ok;
	g_return_val_if_fail(equalizer != NULL, FALSE);

	default_value = normalize_value(
		gtk_editable_get_text(GTK_EDITABLE(equalizer->default_entry)),
		EQ_DEFAULT_DIR_PRESET_FILE);
	extension_value = normalize_value(
		gtk_editable_get_text(GTK_EDITABLE(equalizer->extension_entry)),
		EQ_DEFAULT_PRESET_EXTENSION);

	default_ok = prefs_client_config_set_string(
		equalizer->client, "xmms", "eqpreset_default_file",
		default_value);
	extension_ok = prefs_client_config_set_string(
		equalizer->client, "xmms", "eqpreset_extension",
		extension_value);

	if (default_ok)
		gtk_editable_set_text(GTK_EDITABLE(equalizer->default_entry),
				      default_value);
	if (extension_ok)
		gtk_editable_set_text(GTK_EDITABLE(equalizer->extension_entry),
				      extension_value);

	g_free(default_value);
	g_free(extension_value);
	return default_ok && extension_ok;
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
