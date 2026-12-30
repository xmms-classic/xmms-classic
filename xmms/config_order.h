#ifndef XMMS_CONFIG_ORDER_H
#define XMMS_CONFIG_ORDER_H

#include <glib.h>

#include "libxmms/configfile.h"

#define CONFIG_ORDER_SECTION "xmms-config-order"

typedef struct ConfigEditOrder ConfigEditOrder;

ConfigEditOrder *config_edit_order_new(guint64 timestamp,
				       const gchar *session);
ConfigEditOrder *config_edit_order_copy(const ConfigEditOrder *order);
void config_edit_order_free(gpointer data);
gint config_edit_order_compare(const ConfigEditOrder *a,
			       const ConfigEditOrder *b);
gboolean config_edit_order_equal(const ConfigEditOrder *a,
				 const ConfigEditOrder *b);
guint64 config_edit_order_timestamp(const ConfigEditOrder *order);
const gchar *config_edit_order_session(const ConfigEditOrder *order);
gchar *config_edit_order_to_string(const ConfigEditOrder *order);
ConfigEditOrder *config_edit_order_from_string(const gchar *text);

GHashTable *config_edit_order_table_new(void);
const ConfigEditOrder *config_edit_order_table_get(GHashTable *orders,
						   const gchar *section,
						   const gchar *key);
const ConfigEditOrder *config_edit_order_table_get_identity(
	GHashTable *orders, const gchar *identity);
void config_edit_order_table_put_max(GHashTable *orders,
				     const gchar *section,
				     const gchar *key,
				     const ConfigEditOrder *order);
void config_edit_order_table_put_identity_max(GHashTable *orders,
					      const gchar *identity,
					      const ConfigEditOrder *order);
gchar *config_edit_order_identity(const gchar *section, const gchar *key);
void config_edit_order_identity_split(const gchar *identity,
				      gchar **section, gchar **key);
GHashTable *config_edit_order_journal_read(ConfigFile *journal);
void config_edit_order_journal_write(ConfigFile *journal,
				     GHashTable *orders);

#endif
