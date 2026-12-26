#ifndef CONTROL_REGISTRY_H
#define CONTROL_REGISTRY_H

#include "control_server.h"

gboolean xmms_ctrl_registry_register(XmmsCtrlRegistry *registry, gint fd,
				     const gchar *identity);
gboolean xmms_ctrl_registry_unregister(XmmsCtrlRegistry *registry, gint fd,
				       const gchar *identity);

#endif
