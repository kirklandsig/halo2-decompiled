/* port: one copy for online_host_test.py. Wait after the last choice of
   base, just before the first real bind, until all copies are there. */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "online_host.h"

int main(void)
{
	static const unsigned int ports[] = { 1002, 1000, 1001, 1005, 1006 };
	unsigned int first, base, i;
	alarm(30);
	/* The link check reads the settings. Starting the transport reads
	   them again before it opens the probe socket. */
	if (port_net_title(NULL, &first))
		return 1;
	port_net_reload();
	if (port_net_title(NULL, &base) || base != first)
		return 1;
	printf("%u\n", base);
	fflush(stdout);
	if (getchar() == EOF)
		return 1;

	for (i = 0; i < sizeof(ports) / sizeof(ports[0]); i++)
	{
		struct port_net_address any;
		int s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
		memset(&any, 0, sizeof(any));
		any.family = PORT_NET_FAMILY_IPV4;
		any.port[0] = (unsigned char)((base + ports[i]) >> 8);
		any.port[1] = (unsigned char)(base + ports[i]);
		if (s < 0 || port_net_bind(s, &any))
		{
			port_net_report_bind(ports[i], &any);
			return 1;
		}
	}
	/* A fresh read must not take our own sockets for another copy's. */
	port_net_reload();
	if (port_net_title(NULL, &base) || base != first)
		return 1;
	puts("bound");
	fflush(stdout);
	return getchar() == EOF;
}
