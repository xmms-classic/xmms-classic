/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "settings.h"
#include "../input-config.h"

void vorbis_config_save(const vorbis_config_t *config)
{
	InputConfigUpdate update;

	input_config_update_init(&update);
	input_config_update_set_int(&update, "vorbis", "http_buffer_size",
				    config->http_buffer_size);
	input_config_update_set_int(&update, "vorbis", "http_prebuffer",
				    config->http_prebuffer);
	input_config_update_set_bool(&update, "vorbis", "use_proxy",
				     config->use_proxy);
	input_config_update_set_string(&update, "vorbis", "proxy_host",
				       config->proxy_host);
	input_config_update_set_bool(&update, "vorbis", "save_http_stream",
				     config->save_http_stream);
	input_config_update_set_string(&update, "vorbis", "save_http_path",
				       config->save_http_path);
	input_config_update_set_bool(&update, "vorbis", "tag_override",
				     config->tag_override);
	input_config_update_set_string(&update, "vorbis", "tag_format",
				       config->tag_format);
	input_config_update_set_int(&update, "vorbis", "proxy_port",
				    config->proxy_port);
	input_config_update_set_bool(&update, "vorbis", "proxy_use_auth",
				     config->proxy_use_auth);
	if (config->proxy_user)
		input_config_update_set_string(&update, "vorbis", "proxy_user",
					       config->proxy_user);
	else
		input_config_update_remove(&update, "vorbis", "proxy_user");
	if (config->proxy_pass)
		input_config_update_set_string(&update, "vorbis", "proxy_pass",
					       config->proxy_pass);
	else
		input_config_update_remove(&update, "vorbis", "proxy_pass");
	input_config_update_set_bool(&update, "vorbis", "use_anticlip",
				     config->use_anticlip);
	input_config_update_set_bool(&update, "vorbis", "use_replaygain",
				     config->use_replaygain);
	input_config_update_set_int(&update, "vorbis", "replaygain_mode",
				    config->replaygain_mode);
	input_config_update_set_bool(&update, "vorbis", "use_booster",
				     config->use_booster);
	input_config_update_apply(&update);
}
