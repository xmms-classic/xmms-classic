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

void mpg123_config_save(const MPG123Config *config)
{
	InputConfigUpdate update;

	input_config_update_init(&update);
	input_config_update_set_int(&update, "MPG123", "resolution",
				    config->resolution);
	input_config_update_set_int(&update, "MPG123", "channels",
				    config->channels);
	input_config_update_set_int(&update, "MPG123", "downsample",
				    config->downsample);
	input_config_update_set_int(&update, "MPG123", "http_buffer_size",
				    config->http_buffer_size);
	input_config_update_set_int(&update, "MPG123", "http_prebuffer",
				    config->http_prebuffer);
	input_config_update_set_bool(&update, "MPG123", "use_proxy",
				     config->use_proxy);
	input_config_update_set_string(&update, "MPG123", "proxy_host",
				       config->proxy_host);
	input_config_update_set_int(&update, "MPG123", "proxy_port",
				    config->proxy_port);
	input_config_update_set_bool(&update, "MPG123", "proxy_use_auth",
				     config->proxy_use_auth);
	if (config->proxy_user)
		input_config_update_set_string(&update, "MPG123", "proxy_user",
					       config->proxy_user);
	else
		input_config_update_remove(&update, "MPG123", "proxy_user");
	if (config->proxy_pass)
		input_config_update_set_string(&update, "MPG123", "proxy_pass",
					       config->proxy_pass);
	else
		input_config_update_remove(&update, "MPG123", "proxy_pass");
	input_config_update_set_bool(&update, "MPG123", "save_http_stream",
				     config->save_http_stream);
	input_config_update_set_string(&update, "MPG123", "save_http_path",
				       config->save_http_path);
	input_config_update_set_bool(&update, "MPG123", "cast_title_streaming",
				     config->cast_title_streaming);
	input_config_update_set_bool(&update, "MPG123", "use_udp_channel",
				     config->use_udp_channel);
	input_config_update_set_bool(&update, "MPG123", "title_override",
				     config->title_override);
	input_config_update_set_bool(&update, "MPG123", "disable_id3v2",
				     config->disable_id3v2);
	input_config_update_set_string(&update, "MPG123", "id3_format",
				       config->id3_format);
	input_config_update_set_int(&update, "MPG123", "detect_by",
				    config->detect_by);
	input_config_update_apply(&update);
}
