#include "config.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include <pthread.h>
#include <gtk/gtk.h>
#include "xmms/plugin.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"
#include "libxmms/xmms_paths.h"
#include <mikmod.h>
#include "settings.h"

extern InputPlugin mikmod_ip;

extern MIKMODConfig mikmod_cfg;

extern MDRIVER drv_xmms;


