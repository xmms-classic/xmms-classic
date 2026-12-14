/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
#include "xmms/i18n.h"
#include "libxmms/util.h"
#include "voice.h"


static void voice_about_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void voice_about(void)
{
	static GtkWidget *dialog;

	if (dialog != NULL)
		return;

	dialog = xmms_show_message(
		_("About XMMS Classic Voice Removal Plugin"),
		_("XMMS Classic Voice Removal Plugin\n\n"
		  "A simple voice removal plugin by "
		  "Anders Carlsson <andersca@gnu.org>"),
		_("OK"), FALSE, NULL, NULL);

	g_signal_connect(dialog, "destroy",
			 G_CALLBACK(voice_about_destroyed),
			 &dialog);
}
