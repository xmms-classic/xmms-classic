#ifndef XMMS_FFAUDIO_DNS_FIXTURE_H
#define XMMS_FFAUDIO_DNS_FIXTURE_H

#include <glib.h>

typedef struct FfDnsServer FfDnsServer;

FfDnsServer *ff_dns_server_start(gboolean stall, const char *answer_ip,
				 GError **error);
FfDnsServer *ff_dns_server_start_empty_a(const char *aaaa_ip, GError **error);
void ff_dns_server_stop(FfDnsServer *server);
guint16 ff_dns_server_port(FfDnsServer *server);
guint ff_dns_server_queries(FfDnsServer *server);

#endif
