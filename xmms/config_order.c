/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config_order.h"

#include <string.h>

struct ConfigEditOrder
{
	guint64 timestamp;
	gchar *session;
};

ConfigEditOrder *config_edit_order_new(guint64 timestamp,
				       const gchar *session)
{
	ConfigEditOrder *order = g_new0(ConfigEditOrder, 1);

	order->timestamp = timestamp;
	order->session = g_strdup(session ? session : "");
	return order;
}

ConfigEditOrder *config_edit_order_copy(const ConfigEditOrder *order)
{
	if (!order)
		return NULL;
	return config_edit_order_new(order->timestamp, order->session);
}

void config_edit_order_free(gpointer data)
{
	ConfigEditOrder *order = data;

	if (!order)
		return;
	g_free(order->session);
	g_free(order);
}

static gboolean parse_session_number(const gchar *text, guint64 *value)
{
	gchar *end = NULL;
	guint64 parsed;

	if (!text || !*text)
		return FALSE;
	parsed = g_ascii_strtoull(text, &end, 10);
	if (!end || *end != '\0')
		return FALSE;
	*value = parsed;
	return TRUE;
}

static gint compare_text(const gchar *a, const gchar *b)
{
	guint64 number_a;
	guint64 number_b;
	gint result;

	if (parse_session_number(a, &number_a) &&
	    parse_session_number(b, &number_b))
	{
		if (number_a < number_b)
			return -1;
		if (number_a > number_b)
			return 1;
		return 0;
	}
	result = g_strcmp0(a, b);
	return result < 0 ? -1 : (result > 0 ? 1 : 0);
}

gint config_edit_order_compare(const ConfigEditOrder *a,
			       const ConfigEditOrder *b)
{
	if (a == b)
		return 0;
	if (!a)
		return -1;
	if (!b)
		return 1;
	if (a->timestamp < b->timestamp)
		return -1;
	if (a->timestamp > b->timestamp)
		return 1;
	return compare_text(a->session, b->session);
}

gboolean config_edit_order_equal(const ConfigEditOrder *a,
				 const ConfigEditOrder *b)
{
	return config_edit_order_compare(a, b) == 0;
}

guint64 config_edit_order_timestamp(const ConfigEditOrder *order)
{
	return order ? order->timestamp : 0;
}

const gchar *config_edit_order_session(const ConfigEditOrder *order)
{
	return order ? order->session : NULL;
}

gchar *config_edit_order_to_string(const ConfigEditOrder *order)
{
	if (!order)
		return NULL;
	return g_strdup_printf("%llu:%s",
			       (unsigned long long) order->timestamp,
			       order->session);
}

ConfigEditOrder *config_edit_order_from_string(const gchar *text)
{
	gchar *end = NULL;
	guint64 timestamp;
	ConfigEditOrder *order;

	if (!text || !*text)
		return NULL;
	timestamp = g_ascii_strtoull(text, &end, 10);
	if (!end || *end != ':' || end == text)
		return NULL;
	order = config_edit_order_new(timestamp, end + 1);
	if (!order->session[0])
	{
		config_edit_order_free(order);
		return NULL;
	}
	return order;
}

gchar *config_edit_order_identity(const gchar *section, const gchar *key)
{
	return g_strdup_printf("%s\x1f%s", section ? section : "",
			       key ? key : "");
}

void config_edit_order_identity_split(const gchar *identity,
				      gchar **section, gchar **key)
{
	const gchar *separator;

	if (section)
		*section = NULL;
	if (key)
		*key = NULL;
	if (!identity)
		return;
	separator = strchr(identity, '\x1f');
	if (!separator)
		return;
	if (section)
		*section = g_strndup(identity,
				     (gsize) (separator - identity));
	if (key)
		*key = g_strdup(separator + 1);
}

GHashTable *config_edit_order_table_new(void)
{
	return g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
				     config_edit_order_free);
}

const ConfigEditOrder *config_edit_order_table_get_identity(
	GHashTable *orders, const gchar *identity)
{
	if (!orders || !identity)
		return NULL;
	return g_hash_table_lookup(orders, identity);
}

const ConfigEditOrder *config_edit_order_table_get(GHashTable *orders,
						   const gchar *section,
						   const gchar *key)
{
	gchar *identity;
	const ConfigEditOrder *order;

	if (!orders)
		return NULL;
	identity = config_edit_order_identity(section, key);
	order = g_hash_table_lookup(orders, identity);
	g_free(identity);
	return order;
}

void config_edit_order_table_put_identity_max(GHashTable *orders,
					      const gchar *identity,
					      const ConfigEditOrder *order)
{
	const ConfigEditOrder *existing;

	if (!orders || !identity || !order)
		return;
	existing = g_hash_table_lookup(orders, identity);
	if (existing &&
	    config_edit_order_compare(existing, order) >= 0)
		return;
	g_hash_table_replace(orders, g_strdup(identity),
			     config_edit_order_copy(order));
}

void config_edit_order_table_put_max(GHashTable *orders,
				     const gchar *section,
				     const gchar *key,
				     const ConfigEditOrder *order)
{
	gchar *identity;

	if (!orders || !order)
		return;
	identity = config_edit_order_identity(section, key);
	config_edit_order_table_put_identity_max(orders, identity, order);
	g_free(identity);
}

static gint hex_value(gchar c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static gchar *hex_encode(const gchar *text)
{
	static const gchar digits[] = "0123456789abcdef";
	const guchar *bytes = (const guchar *) (text ? text : "");
	gsize length = strlen((const gchar *) bytes);
	gchar *encoded = g_malloc(length * 2 + 1);
	gsize i;

	for (i = 0; i < length; i++)
	{
		encoded[i * 2] = digits[bytes[i] >> 4];
		encoded[i * 2 + 1] = digits[bytes[i] & 0x0f];
	}
	encoded[length * 2] = '\0';
	return encoded;
}

static gchar *hex_decode(const gchar *text)
{
	gsize length;
	gsize i;
	gchar *decoded;

	if (!text)
		return NULL;
	length = strlen(text);
	if (length % 2)
		return NULL;
	decoded = g_malloc(length / 2 + 1);
	for (i = 0; i < length; i += 2)
	{
		gint high = hex_value(text[i]);
		gint low = hex_value(text[i + 1]);

		if (high < 0 || low < 0)
		{
			g_free(decoded);
			return NULL;
		}
		decoded[i / 2] = (gchar) ((high << 4) | low);
	}
	decoded[length / 2] = '\0';
	return decoded;
}

static gchar *metadata_key(const gchar *section, const gchar *key)
{
	gchar *section_hex = hex_encode(section);
	gchar *key_hex = hex_encode(key);
	gchar *result = g_strdup_printf("%s.%s", section_hex, key_hex);

	g_free(section_hex);
	g_free(key_hex);
	return result;
}

static gboolean parse_metadata_key(const gchar *text, gchar **section,
				   gchar **key)
{
	const gchar *dot;
	gchar *section_hex;
	gchar *key_hex;

	if (!text || !(dot = strchr(text, '.')))
		return FALSE;
	section_hex = g_strndup(text, (gsize) (dot - text));
	key_hex = g_strdup(dot + 1);
	*section = hex_decode(section_hex);
	*key = hex_decode(key_hex);
	g_free(section_hex);
	g_free(key_hex);
	if (!*section || !*key)
	{
		g_clear_pointer(section, g_free);
		g_clear_pointer(key, g_free);
		return FALSE;
	}
	return TRUE;
}

GHashTable *config_edit_order_journal_read(ConfigFile *journal)
{
	GHashTable *orders = config_edit_order_table_new();
	GList *section_node;

	for (section_node = journal ? journal->sections : NULL;
	     section_node; section_node = g_list_next(section_node))
	{
		ConfigSection *section = section_node->data;
		GList *line_node;

		if (g_strcmp0(section->name, CONFIG_ORDER_SECTION) != 0)
			continue;
		for (line_node = section->lines; line_node;
		     line_node = g_list_next(line_node))
		{
			ConfigLine *line = line_node->data;
			ConfigEditOrder *order;
			gchar *order_section = NULL;
			gchar *order_key = NULL;

			if (!parse_metadata_key(line->key, &order_section,
						&order_key))
				continue;
			order = config_edit_order_from_string(line->value);
			if (order)
			{
				config_edit_order_table_put_max(
					orders, order_section, order_key,
					order);
				config_edit_order_free(order);
			}
			g_free(order_section);
			g_free(order_key);
		}
	}
	return orders;
}

static gint compare_key_ptrs(gconstpointer a, gconstpointer b)
{
	return g_strcmp0(*(gchar * const *) a, *(gchar * const *) b);
}

void config_edit_order_journal_write(ConfigFile *journal, GHashTable *orders)
{
	GPtrArray *keys;
	GHashTableIter iter;
	gpointer key;
	guint i;

	if (!journal || !orders || g_hash_table_size(orders) == 0)
		return;
	keys = g_ptr_array_new_with_free_func(g_free);
	g_hash_table_iter_init(&iter, orders);
	while (g_hash_table_iter_next(&iter, &key, NULL))
		g_ptr_array_add(keys, g_strdup(key));
	g_ptr_array_sort(keys, compare_key_ptrs);
	for (i = 0; i < keys->len; i++)
	{
		const gchar *identity = g_ptr_array_index(keys, i);
		const ConfigEditOrder *order = g_hash_table_lookup(orders,
								   identity);
		gchar *section = NULL;
		gchar *key_name = NULL;
		gchar *encoded;
		gchar *value;

		config_edit_order_identity_split(identity, &section,
						 &key_name);
		if (!section || !key_name || !order)
		{
			g_free(section);
			g_free(key_name);
			continue;
		}
		encoded = metadata_key(section, key_name);
		value = config_edit_order_to_string(order);
		xmms_cfg_write_string(journal, CONFIG_ORDER_SECTION, encoded,
				      value);
		g_free(value);
		g_free(encoded);
		g_free(section);
		g_free(key_name);
	}
	g_ptr_array_free(keys, TRUE);
}
