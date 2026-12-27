/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_window.h"

void vis_window_style_install(void)
{
	GtkCssProvider *provider = gtk_css_provider_new();

#if GTK_MAJOR_VERSION > 4 || \
	(GTK_MAJOR_VERSION == 4 && GTK_MINOR_VERSION >= 12)
	gtk_css_provider_load_from_string(provider,
					  "picture { background-color: black; }"
					  "glarea { background-color: black; }");
#else
	gtk_css_provider_load_from_data(provider,
					"picture { background-color: black; }"
					"glarea { background-color: black; }",
					-1);
#endif
	gtk_style_context_add_provider_for_display(
		gdk_display_get_default(), GTK_STYLE_PROVIDER(provider),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(provider);
}
