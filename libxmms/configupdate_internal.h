#ifndef XMMS_CONFIGUPDATE_INTERNAL_H
#define XMMS_CONFIGUPDATE_INTERNAL_H

#include "configfile.h"

typedef gboolean (*XmmsCfgChangeHandler)(const XmmsCfgChange *changes,
					 guint n_changes,
					 gpointer data);

void xmms_cfg_set_change_handler(XmmsCfgChangeHandler handler,
				 gpointer data);

#endif
