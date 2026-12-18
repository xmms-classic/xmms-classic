#ifndef XMMS_PREFS_LAUNCH_H
#define XMMS_PREFS_LAUNCH_H

#include <glib.h>

#include "libxmms/prefs_identity.h"

#define PREFS_CLIENT_IDENTITY XMMS_PREFS_IDENTITY
#define ABOUT_CLIENT_IDENTITY XMMS_ABOUT_IDENTITY

gboolean prefs_client_registered(void);
void prefs_client_show(gboolean vis_page);
void prefs_client_show_about(void);
void prefs_client_present_windows(void);

#endif
