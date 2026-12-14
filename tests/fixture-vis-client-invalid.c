/*  XMMS - Cross-platform multimedia player
 *
 *  A vis client module whose descriptor fails the shared validation
 *  rules: future ABI version and no name. Both the vis client host and
 *  the player core scan must reject it.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "libxmms/visclient.h"

const XmmsVisClient *xmms_vis_client_info(void)
{
	static const XmmsVisClient broken = {
		.abi_version = XMMS_VIS_CLIENT_ABI_VERSION + 1,
		.size = sizeof (broken),
		.description = "Broken fixture visualizer",
	};

	return &broken;
}
