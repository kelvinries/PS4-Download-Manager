#ifndef PS4DM_DNS_H
#define PS4DM_DNS_H

#include <netinet/in.h>

/* Name to IPv4 address without the C library's resolver, which on the PS4 has no resolv.conf to read:
 * a plain DNS query over UDP. A literal address is returned as is. The servers come from $PS4DM_DNS
 * ("ip[:port],ip[:port]") or default to public resolvers. Returns 1 and fills *out, or 0. */
int dns_resolve(const char *host, struct in_addr *out);

#endif
