#ifndef XMMS_CONFIG_JOURNAL_H
#define XMMS_CONFIG_JOURNAL_H

#include <glib.h>

#include "libxmms/configfile.h"
#include "config_merge.h"

gchar *config_journal_build(ConfigMergePlan *plan, ConfigMergeResult *result,
			    ConfigFile *merged, gsize *length);
gboolean config_journal_write(const gchar *filename, const gchar *payload,
			      gsize length, gchar **error);

#endif
