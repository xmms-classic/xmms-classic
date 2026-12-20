/*
 *  cddb.c  Copyright 1999-2003 Haavard Kvaalen <havardk@xmms.org>
 *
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


#include "cddb.h"
#include "http.h"
#include "cdaudio.h"
#include "cdinfo.h"
#include <libxmms/util.h>
#include <gtk/gtk.h>
#include <stdarg.h>
#include <dirent.h>
#include <pthread.h>
#include "xmms/i18n.h"


static guint32 cached_id = 0;
static GtkWidget *server_dialog, *server_view;
static GtkWidget *debug_window, *debug_list, *debug_scroll;
static GList *debug_messages = NULL;
static GList *temp_messages = NULL;
static pthread_mutex_t list_mutex = PTHREAD_MUTEX_INITIALIZER;
static guint cddb_timeout_id;

void configure_set_cddb_server(gchar *server);

static void cddb_log(gchar *str, ...)
{
	static GList *end_ptr = NULL;
	static gint message_num = 0;
	va_list args;
	char *text;

	va_start(args, str);
	text = g_strdup_vprintf(str, args);
	va_end(args);

	message_num++;
	debug_messages = g_list_prepend(debug_messages, text);
	if (!end_ptr)
		end_ptr = debug_messages;
	if (message_num > CDDB_LOG_MAX)
	{
		GList *temp;

		temp = g_list_previous(end_ptr);
		temp->next = NULL;
		g_free(end_ptr->data);
		g_list_free_1(end_ptr);
		end_ptr = temp;
		message_num--;
	}
	if (debug_window)
	{
		pthread_mutex_lock(&list_mutex);
		temp_messages = g_list_append(temp_messages, g_strdup(text));
		pthread_mutex_unlock(&list_mutex);
	}
}

static gint cddb_sum(gint in)
{
	gint retval = 0;

	while (in > 0)
	{
		retval += in % 10;
		in /= 10;
	}
	return retval;
}

guint32 cdda_cddb_compute_discid(cdda_disc_toc_t *info)
{
	gint i;
	guint high = 0, low;

	for (i = info->first_track; i <= info->last_track; i++)
		high += cddb_sum(info->track[i].minute * 60 + info->track[i].second);

	low = (info->leadout.minute * 60 + info->leadout.second) -
		(info->track[info->first_track].minute * 60 +
		 info->track[info->first_track].second);

	return ((high % 0xff) << 24 | low << 8 | (info->last_track - info->first_track + 1));
}

static char * cddb_generate_offset_string(cdda_disc_toc_t *info)
{
	char *buffer;
	int i;

	buffer = g_malloc(info->last_track * 7 + 1);

	sprintf(buffer, "%d", LBA(info->track[info->first_track]));

	for (i = info->first_track + 1; i <= info->last_track; i++)
		sprintf(buffer, "%s+%d", buffer, LBA(info->track[i]));

	return buffer;
}

static gchar * cddb_generate_hello_string(void)
{
	static char *buffer;

	if (buffer == NULL)
	{
		char *env, *client = NULL, *version = NULL, **strs = NULL;

		env = getenv("XMMS_CDDB_CLIENT_NAME");
		if (env)
		{
			strs = g_strsplit(env, " ", 2);
			if (strs && strs[0] && strs[1])
			{
				client = strs[0];
				version = strs[1];
			}
		}

		if (!client || !version)
		{
			client = PACKAGE;
			version = VERSION;
		}

		buffer = g_strdup_printf("&hello=nobody+localhost+%s+%s",
					 client, version);
		if (strs)
			g_strfreev(strs);
	}
	return buffer;
}

static gint cddb_http_open_connection(gchar * server, gint port)
{
	gint sock;
	gchar *status;

	if((sock = http_open_connection(server, 80)) == 0)
		status = "Failed";
	else
		status = "OK";

	cddb_log("Connecting to CDDB-server %s: %s", server, status);
	return sock;
}


static gboolean cddb_query(gchar *server, cdda_disc_toc_t *info, cddb_disc_header_t *cddb_info)
{

	gint sock;
	gchar *offsets, *getstr;
	gchar buffer[256];
	gchar **response;
	gint i;

	if((sock = cddb_http_open_connection(server, 80)) == 0)
		return FALSE;

	offsets = cddb_generate_offset_string(info);

	cddb_log("Sending query-command. Disc ID: %08x", cdda_cddb_compute_discid(info));

	getstr = g_strdup_printf(
		"GET /~cddb/cddb.cgi?cmd=cddb+query+%08x+%d+%s+%d%s&proto=%d HTTP/1.0\r\n\r\n",
		cdda_cddb_compute_discid(info), info->last_track - info->first_track + 1,
		offsets, (info->leadout.minute * 60 + info->leadout.second),
		cddb_generate_hello_string(), cdda_cfg.cddb_protocol_level);

	g_free(offsets);
	write(sock, getstr, strlen(getstr));
	g_free(getstr);

	if (http_read_first_line(sock, buffer, 256) < 0)
	{
		http_close_connection(sock);
		return FALSE;
	}

	http_close_connection(sock);
	response = g_strsplit(buffer, " ", 4);

	cddb_log("Query response: %s", buffer);

	switch(strtol(response[0], NULL, 10))
	{
		case 200:
			for (i = 0; i < 4; i++)
			{
				if (response[i] == NULL)
				{
					g_strfreev(response);
					return FALSE;
				}
			}
			cddb_info->category = g_strdup(response[1]);
			cddb_info->discid = strtoul(response[2], NULL, 16);
			break;
		default:
			g_strfreev(response);
			return FALSE;
	}

	g_strfreev(response);
	return TRUE;
}

static gint cddb_check_protocol_level(gchar *server)
{
	int level = 0, sock, n;
	char *str, buffer[256];

	if((sock = cddb_http_open_connection(server, 80)) == 0)
		return 0;

	str = g_strdup_printf(
		"GET /~cddb/cddb.cgi?cmd=stat%s&proto=1 HTTP/1.0\r\n\r\n",
		cddb_generate_hello_string());

	write(sock, str, strlen(str));
	g_free(str);

	if ((n = http_read_first_line(sock, buffer, 256)) < 0 ||
	    atoi(buffer) != 210)
	{
		if (n > 0)
			cddb_log("Getting cddb protocol level failed: %s",
				 buffer);
		else
			cddb_log("Getting cddb protocol level failed.");

		http_close_connection(sock);
		return 0;
	}

	while (http_read_line(sock, buffer, 256) >= 0)
	{
		g_strstrip(buffer);
		if (!strncmp(buffer, "max proto:", 10))
			level = atoi(buffer + 10);
		if (!strcmp(buffer, "."))
			break;
	}
	http_close_connection(sock);
	cddb_log("Getting cddb protocol level. Got level %d", level);
	return (MIN(level, CDDB_MAX_PROTOCOL_LEVEL));
}

#define BUF2SIZE (80*3)

static gboolean cddb_read(gchar *server, cddb_disc_header_t *cddb_info, cdinfo_t *cdinfo)
{
	gint sock;
	gchar *readstr;
	gchar buffer[256], buffer2[BUF2SIZE];
	gchar *realstr, *temp;
	gint len, command, bufs;
	gint num, oldnum;

	if((sock = cddb_http_open_connection(server, 80)) == 0)
		return FALSE;

	cddb_log("Sending read-command. Disc ID: %08x. Category: %s",
		 cddb_info->discid, cddb_info->category);

	readstr = g_strdup_printf(
		"GET /~cddb/cddb.cgi?cmd=cddb+read+%s+%08x%s&proto=%d HTTP/1.0\r\n\r\n",
		cddb_info->category, cddb_info->discid, cddb_generate_hello_string(),
		cdda_cfg.cddb_protocol_level);

	write(sock, readstr, strlen(readstr));
	g_free(readstr);

	if (http_read_first_line(sock, buffer, 256) < 0)
	{
		http_close_connection(sock);
		return FALSE;
	}

	cddb_log("Read response: %s", buffer);

	command = 1;
	bufs = 0;
	oldnum = -1;
	do {
		realstr = strchr(buffer, '=');
  		if (buffer[0] == '#' || !realstr)
  			continue;

		realstr++;
		len = strlen(realstr);

		switch (command) {
			case 1:
				if (!strncmp(buffer, "DISCID", 6))
					break;
				command++;
			case 2:
				if (!strncmp(buffer, "DTITLE", 6))
				{
					strncpy(buffer2 + bufs, realstr, BUF2SIZE - bufs);
					bufs += len;
					break;
				}
				if (bufs > 0)
				{
					buffer2[BUF2SIZE-1] = '\0';
					if ((temp = strstr(buffer2, " / ")) != NULL)
					{
						cdda_cdinfo_cd_set(cdinfo, g_strdup(temp+3), g_strndup(buffer2, temp-buffer2));
					}
					else
						cdda_cdinfo_cd_set(cdinfo, g_strdup(buffer2), g_strdup(buffer2));
					bufs = 0;
				}
				command++;
			case 3:
				if (!strncmp(buffer, "TTITLE", 6))
				{
					num = atoi(buffer + 6);
					if (oldnum < 0 || num == oldnum)
					{
						strncpy(buffer2 + bufs, realstr, BUF2SIZE - bufs);
						bufs += len;
					}
					else
					{
						buffer2[BUF2SIZE - 1] = '\0';
						cdda_cdinfo_track_set(cdinfo, oldnum + 1, NULL, g_strdup(buffer2));
						strncpy(buffer2, realstr, BUF2SIZE);
						bufs = len;
					}
					oldnum = num;
					break;
				}
				if (oldnum >= 0)
					cdda_cdinfo_track_set(cdinfo, oldnum + 1, NULL, g_strdup(buffer2));
				bufs = 0;
				oldnum = -1;
				command++;
			case 4:
				if (!strncmp(buffer, "EXTD", 4))
				{
					break;
				}
				command++;
			case 5:
				if (!strncmp(buffer, "EXTT", 4))
				{
					break;
				}
				command++;
			case 6:
				if (!strncmp(buffer, "PLAYORDER", 9))
				{
					break;
				}
				command++;
			default:
				g_log(NULL, G_LOG_LEVEL_WARNING, "%s: illegal cddb-data: %s", PACKAGE, buffer);
				break;
		}

	} while (http_read_line(sock, buffer, 256) >= 0);

	if (oldnum >= 0)
		cdda_cdinfo_track_set(cdinfo, oldnum + 1, NULL, g_strdup(buffer2));

	http_close_connection(sock);
	return TRUE;
}

static gint cddb_get_protocol_level(void)
{
	if (cdda_cfg.cddb_protocol_level < 1)
		cdda_cfg.cddb_protocol_level =
			cddb_check_protocol_level(cdda_cfg.cddb_server);

	return cdda_cfg.cddb_protocol_level;
}

static GList * cddb_get_server_list(gchar *server, gint protocol_level)
{
	gint sock;
	gchar *getstr;
	gchar buffer[256];
	gchar **message;
	GList *list = NULL;

	if((sock = cddb_http_open_connection(server, 80)) == 0)
		return NULL;

	cddb_log("Sending sites-command");

	getstr = g_strdup_printf(
		"GET /~cddb/cddb.cgi?cmd=sites%s&proto=%d HTTP/1.0\r\n\r\n",
		cddb_generate_hello_string(), protocol_level);

	write(sock, getstr, strlen(getstr));
	g_free(getstr);

	if (http_read_first_line(sock, buffer, 256) < 0)
	{
		http_close_connection(sock);
		return NULL;
	}

	cddb_log("Sites response: %s", buffer);

	switch (atoi(buffer))
	{
		case 210:
			while ((http_read_line(sock, buffer, 256)) > 1)
			{
				message = g_strsplit(buffer, " ", 6);
				if (message && message[0] && message[1] &&
				    !strcasecmp(message[1], "http"))
				{
					list = g_list_prepend(list, message);
				}
				else
				{
					g_strfreev(message);
				}
			}
			list = g_list_reverse(list);
			break;
		case 401:
			break;
		default:
			break;
	}
	http_close_connection(sock);
	return list;
}

int search_for_discid(char *abs_filename,char **cddb_file,guint32 disc_id){
    struct dirent *tmpdir;
    DIR *dir;
    char tmp_id[10];

    if ((dir = opendir(abs_filename)) == NULL) {
        return(0);
    }

    memset(tmp_id,0,10);

    sprintf(tmp_id,"%08x",disc_id);
    while ((tmpdir = readdir(dir)) != NULL) {


        if (!strncmp(tmp_id,tmpdir->d_name,8)){
            if ((cddb_file[0] = (char *) g_malloc(strlen(abs_filename)+strlen(tmpdir->d_name)+1)) == NULL) {
                return(0);
            }

            strcpy(cddb_file[0],abs_filename);
            if (cddb_file[0][strlen(cddb_file[0])-1] != '/'){
                strcat(cddb_file[0],"/");
            }
            strcat(cddb_file[0],tmpdir->d_name);

            closedir(dir);
            return(1);
        }

    }
    closedir(dir);

    return(0);
}

int scan_cddb_dir(char *server,char **cddb_file,guint32 disc_id){

    struct dirent *tmp;
    DIR *dir;
    char abs_filename[FILENAME_MAX];
    struct stat st;

    if ((dir = opendir(&server[7])) == NULL) {
        return 0;
    }

    while (((tmp = readdir(dir)) != NULL)) {
        strcpy(abs_filename,&server[7]);
        if (abs_filename[strlen(abs_filename)-1] != '/'){
            strcat(abs_filename,"/");
        }
        strcat(abs_filename,tmp->d_name);

        if ((tmp->d_name[0] != '.') && (stat(abs_filename,&st)!= -1) && (S_ISDIR(st.st_mode)) && (search_for_discid(abs_filename,cddb_file,disc_id))){
            break;
        }

    }

    closedir(dir);
    return(cddb_file[0]!=NULL);
}

int cddb_read_file(char *file, cddb_disc_header_t *cddb_info, cdinfo_t *cdinfo)
{
    FILE *fd;
    gchar buffer[256], buffer2[BUF2SIZE];
    gchar *realstr, *temp;
    gint len, command, bufs;
    gint num, oldnum;

    if((fd = fopen(file,"r")) == NULL)
        return 0;

    command = 1;
    bufs = 0;
    oldnum = -1;
    while (fgets(buffer, 256,fd) != NULL){
        realstr = strchr(buffer, '=');
        if (buffer[0] == '#' || !realstr)
            continue;

        realstr++;
        len = strlen(realstr);
	if (realstr[len-1] == '\n')
	    realstr[--len] = '\0';

        switch (command) {
            case 1:
                if (!strncmp(buffer, "DISCID", 6))
                    break;
                command++;
            case 2:
                if (!strncmp(buffer, "DTITLE", 6))
                {
                    strncpy(buffer2 + bufs, realstr, BUF2SIZE - bufs);
                    bufs += len;
                    break;
                }
                if (bufs > 0)
                {
                    buffer2[BUF2SIZE-1] = '\0';
                    if ((temp = strstr(buffer2, " / ")) != NULL)
                    {
                        cdda_cdinfo_cd_set(cdinfo, g_strdup(temp+3), g_strndup(buffer2, temp-buffer2));
                    }
                    else
                        cdda_cdinfo_cd_set(cdinfo, g_strdup(buffer2), g_strdup(buffer2));
                    bufs = 0;
                }
                command++;
            case 3:
                if (!strncmp(buffer, "TTITLE", 6))
                {
                    num = atoi(buffer + 6);
                    if (oldnum < 0 || num == oldnum)
                    {
                        strncpy(buffer2 + bufs, realstr, BUF2SIZE - bufs);
                        bufs += len;
                    }
                    else
                    {
                        buffer2[BUF2SIZE - 1] = '\0';
                        cdda_cdinfo_track_set(cdinfo, oldnum + 1, NULL, g_strdup(buffer2));
                        strncpy(buffer2, realstr, BUF2SIZE);
                        bufs = len;
                    }
                    oldnum = num;
                    break;
                }
                if (oldnum >= 0)
                    cdda_cdinfo_track_set(cdinfo, oldnum + 1, NULL, g_strdup(buffer2));
		bufs = 0;
		oldnum = -1;
                command++;
            case 4:
                if (!strncmp(buffer, "EXTD", 4))
                {
                    break;
                }
                command++;
            case 5:
                if (!strncmp(buffer, "EXTT", 4))
                {
                    break;
                }
                command++;
            case 6:
                if (!strncmp(buffer, "PLAYORDER", 9))
                {
                    break;
                }
                command++;
            default:
                g_log(NULL, G_LOG_LEVEL_WARNING, "%s: illegal cddb-data: %s", PACKAGE, buffer);
                break;
        }

    }

    if (oldnum >= 0)
	cdda_cdinfo_track_set(cdinfo, oldnum + 1, NULL, g_strdup(buffer2));

    fclose(fd);
    return(1);
}


void cdda_cddb_get_info(cdda_disc_toc_t *toc, cdinfo_t *cdinfo)
{
	guint32 disc_id;
	cddb_disc_header_t cddb_disc_info;
    char *cddb_file[1];
	disc_id = cdda_cddb_compute_discid(toc);
    cddb_file[0]=NULL;

    if ((cached_id != disc_id) && (strncmp(cdda_cfg.cddb_server,"file://",7) != 0))
	{
		if (cddb_get_protocol_level() == 0)
			return;

		cached_id = disc_id;
		if(!cddb_query(cdda_cfg.cddb_server, toc, &cddb_disc_info))
			return;
		if(!cddb_read(cdda_cfg.cddb_server, &cddb_disc_info, cdinfo))
			return;
		cdinfo->is_valid = TRUE;

    } else  if ((cached_id != disc_id) && (strncmp(cdda_cfg.cddb_server,"file://",7) == 0)){
        cached_id = disc_id;
        if(!scan_cddb_dir(cdda_cfg.cddb_server,cddb_file,disc_id))
            return;
        if(!cddb_read_file(cddb_file[0],&cddb_disc_info, cdinfo)){
            g_free(cddb_file[0]);
            return;
        }
        cdinfo->is_valid = TRUE;
	g_free(cddb_file[0]);
	}
}

void cdda_cddb_set_server(const gchar *new_server)
{
	if (strcmp(cdda_cfg.cddb_server, new_server))
	{
		g_free(cdda_cfg.cddb_server);
		cdda_cfg.cddb_server = g_strdup(new_server);
		cdda_cfg.cddb_protocol_level = 0;
		cached_id = 0;
	}
}


static gchar* cddb_position_string(gchar * input)
{
	gchar deg[4], min[3];
	if (input == NULL || strlen(input) < 7)
		return g_strdup("");
	strncpy(deg, input + 1, 3);
	deg[3] = '\0';
	strncpy(min, input + 5, 2);
	min[2] = '\0';
	return g_strdup_printf("%2d°%s'%c", atoi(deg), min, input[0]);
}

static void cddb_window_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

static void server_column_setup(GtkSignalListItemFactory * factory,
				gpointer list_item, gpointer data)
{
	GtkWidget *label = gtk_label_new("");

	(void) factory;
	(void) data;

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_list_item_set_child(GTK_LIST_ITEM(list_item), label);
}

static void server_column_bind(GtkSignalListItemFactory * factory,
			       gpointer list_item, gpointer data)
{
	GtkStringList *row;
	guint column = GPOINTER_TO_INT(data);

	(void) factory;

	row = gtk_list_item_get_item(GTK_LIST_ITEM(list_item));
	if (!row)
		return;
	gtk_label_set_text(
	(GTK_LABEL(gtk_list_item_get_child(GTK_LIST_ITEM(list_item)))),
		gtk_string_list_get_string(row, column));
}

static void cddb_server_dialog_ok_cb(GtkWidget *w, gpointer data)
{
	GtkEntry *entry = GTK_ENTRY(data);
	GtkSelectionModel *selection;
	GtkBitset *selected;
	GtkStringList *row;
	guint pos;

	selection = gtk_column_view_get_model(GTK_COLUMN_VIEW(server_view));
	selected = gtk_selection_model_get_selection(selection);
	pos = gtk_bitset_get_minimum(selected);
	if (!gtk_bitset_contains(selected, pos))
	{
		g_object_unref(selected);
		return;
	}
	row = g_list_model_get_item(G_LIST_MODEL(selection), pos);
	if (row)
	{
		const char *text = gtk_string_list_get_string(row, 0);

		cdda_cddb_set_server(text);
		gtk_editable_set_text(GTK_EDITABLE(entry), text);
		g_object_unref(row);
	}
	g_object_unref(selected);
	gtk_window_destroy(GTK_WINDOW(server_dialog));
}

static void cddb_server_dialog_activated(GtkColumnView * view, guint position,
					 gpointer data)
{
	(void) position;

	cddb_server_dialog_ok_cb(GTK_WIDGET(view), data);
}

static void cddb_server_dialog_response(GtkDialog * dialog, gint response,
					gpointer data)
{
	if (response == GTK_RESPONSE_OK)
		cddb_server_dialog_ok_cb(GTK_WIDGET(dialog), data);
	else
		gtk_window_destroy(GTK_WINDOW(dialog));
}

static void cddb_scroll_log_to_end(void)
{
	GtkAdjustment *adj;

	if (!debug_scroll)
		return;
	adj = gtk_scrolled_window_get_vadjustment(
		GTK_SCROLLED_WINDOW(debug_scroll));
	gtk_adjustment_set_value(adj, gtk_adjustment_get_upper(adj) -
				 gtk_adjustment_get_page_size(adj));
}

void cdda_cddb_show_server_dialog(GtkWidget *w, gpointer data)
{
	GtkWidget *vbox, *scrolled;
	GtkEntry *server_entry = GTK_ENTRY(data);
	char *titles[4], *server;
	GList *servers;
	int level, col;
	GtkListItemFactory *factory;
	GtkColumnViewColumn *column;
	GtkSelectionModel *selection;
	GListStore *store;

	if (server_dialog)
		return;

	titles[0] = _("Server");
	titles[1] = _("Latitude");
	titles[2] = _("Longitude");
	titles[3] = _("Description");

	server = g_strdup(gtk_editable_get_text(GTK_EDITABLE(server_entry)));

	if ((level = cddb_check_protocol_level(server)) < 3)
	{
		if (!level)
			xmms_show_message(_("CDDB"),
					  _("Unable to connect to CDDB-server"),
					  _("OK"), FALSE, NULL, NULL);
		else
			xmms_show_message(_("CDDB"),
					  _("Can't get server list from the "
					    "current CDDB-server\n"
					    "Unsupported CDDB protocol level"),
					  _("OK"), FALSE, NULL, NULL);
		g_free(server);
		return;
	}
	if ((servers = cddb_get_server_list(server, level)) == NULL)
	{
		xmms_show_message(_("CDDB"),
				  _("No site information available"),
				  _("OK"), FALSE, NULL, NULL);
		g_free(server);
		return;
	}
	g_free(server);

	server_dialog = gtk_dialog_new_with_buttons(_("CDDB servers"), NULL,
						     GTK_DIALOG_MODAL,
						     _("_OK"), GTK_RESPONSE_OK,
						     _("_Cancel"),
						     GTK_RESPONSE_CANCEL,
						     NULL);
	g_signal_connect(server_dialog, "destroy",
			 G_CALLBACK(cddb_window_destroyed), &server_dialog);
	g_signal_connect(server_dialog, "response",
			 G_CALLBACK(cddb_server_dialog_response), data);
	gtk_dialog_set_default_response(GTK_DIALOG(server_dialog),
					GTK_RESPONSE_OK);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_margin_start(vbox, 15);
	gtk_widget_set_margin_end(vbox, 15);
	gtk_widget_set_margin_top(vbox, 15);
	gtk_widget_set_margin_bottom(vbox, 15);
	gtk_box_append(GTK_BOX(gtk_dialog_get_content_area(
				GTK_DIALOG(server_dialog))), vbox);

	store = g_list_store_new(GTK_TYPE_STRING_LIST);
	selection = GTK_SELECTION_MODEL(
		gtk_single_selection_new(G_LIST_MODEL(store)));
	server_view = gtk_column_view_new(selection);
	g_signal_connect(server_view, "activate",
			 G_CALLBACK(cddb_server_dialog_activated), data);

	for (col = 0; col < 4; col++)
	{
		factory = GTK_LIST_ITEM_FACTORY(
			g_object_new(GTK_TYPE_SIGNAL_LIST_ITEM_FACTORY,
				     NULL));
		g_signal_connect(factory, "setup",
				 G_CALLBACK(server_column_setup), NULL);
		g_signal_connect(factory, "bind",
				 G_CALLBACK(server_column_bind),
				 GINT_TO_POINTER(col));
		column = gtk_column_view_column_new(titles[col], factory);
		gtk_column_view_append_column(GTK_COLUMN_VIEW(server_view),
					      column);
		g_object_unref(factory);
		g_object_unref(column);
	}

	scrolled = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
				       GTK_POLICY_AUTOMATIC,
				       GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled),
				       server_view);
	gtk_box_append(GTK_BOX(vbox), scrolled);
	gtk_widget_set_vexpand(scrolled, TRUE);

	while (servers)
	{
		char *cells[4];
		GtkStringList *row;
		int i;

		cells[0] = g_strdup(((char**) servers->data)[0]);
		cells[1] = cddb_position_string(((char**) servers->data)[4]);
		cells[2] = cddb_position_string(((char**) servers->data)[5]);
		cells[3] = g_strdup(((char**) servers->data)[6]);
		row = gtk_string_list_new((const char * const *) cells);
		g_list_store_append(store, row);
		g_object_unref(row);
		for (i = 0; i < 4; i++)
			g_free(cells[i]);
		g_strfreev(servers->data);
		servers = g_list_next(servers);
	}
	g_list_free(servers);

	gtk_window_present(GTK_WINDOW(server_dialog));
}

static gboolean cddb_update_log_window(gpointer data)
{
	if (!debug_window)
	{
		cddb_timeout_id = 0;
		return FALSE;
	}

	pthread_mutex_lock(&list_mutex);
	if (temp_messages != NULL)
	{
		GList *temp;
		for (temp = temp_messages; temp; temp = temp->next)
		{
			GtkWidget *label;
			char *text = temp->data;

			label = gtk_label_new(text);
			gtk_label_set_xalign(GTK_LABEL(label), 0.0);
			gtk_list_box_append(GTK_LIST_BOX(debug_list), label);
			g_free(text);
		}
		cddb_scroll_log_to_end();
		g_list_free(temp_messages);
		temp_messages = NULL;
	}
	pthread_mutex_unlock(&list_mutex);
	return TRUE;
}


void cdda_cddb_show_network_window(GtkWidget *w, gpointer data)
{
	GtkWidget *vbox, *bbox, *close;
	GList *temp;

	if (debug_window)
		return;

	debug_window = gtk_window_new();
	g_signal_connect(debug_window, "destroy",
			 G_CALLBACK(cddb_window_destroyed), &debug_window);
	gtk_window_set_title(GTK_WINDOW(debug_window), "CDDB networkdebug");
	gtk_window_set_default_size(GTK_WINDOW(debug_window), 400, 150);

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	gtk_window_set_child(GTK_WINDOW(debug_window), vbox);

	debug_scroll = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(debug_scroll),
				       GTK_POLICY_AUTOMATIC, GTK_POLICY_ALWAYS);
	debug_list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(debug_list),
					GTK_SELECTION_NONE);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(debug_scroll),
				       debug_list);
	gtk_box_append(GTK_BOX(vbox), debug_scroll);
	gtk_widget_set_vexpand(debug_scroll, TRUE);

	temp = debug_messages;
	while (temp)
	{
		GtkWidget *label = gtk_label_new(temp->data);

		gtk_label_set_xalign(GTK_LABEL(label), 0.0);
		gtk_list_box_insert(GTK_LIST_BOX(debug_list), label, 0);
		temp = g_list_next(temp);
	}

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);

	close = gtk_button_new_with_label(_("Close"));
	g_signal_connect_swapped(close, "clicked",
				 G_CALLBACK(gtk_window_destroy), debug_window);
	gtk_box_append(GTK_BOX(bbox), close);
	gtk_window_set_default_widget(GTK_WINDOW(debug_window), close);

	cddb_scroll_log_to_end();
	cddb_timeout_id = g_timeout_add(500, cddb_update_log_window, NULL);
	gtk_window_present(GTK_WINDOW(debug_window));
}

void cddb_quit(void)
{
	if (cddb_timeout_id)
		g_source_remove(cddb_timeout_id);
	cddb_timeout_id = 0;
}
