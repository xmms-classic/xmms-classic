#ifndef XMMS_FILE_INFO_DIALOG_TEST_H
#define XMMS_FILE_INFO_DIALOG_TEST_H

#include <gtk/gtk.h>

GtkWidget *file_info_test_find_named(GtkWidget *root, const char *name);
GtkWidget *file_info_test_find_window(const char *name);
const gchar *file_info_test_entry_text(GtkWidget *dialog, const char *name);
gboolean file_info_test_wait_idle(GtkWidget *dialog);

#endif
