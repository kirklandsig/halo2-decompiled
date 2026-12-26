/* port: one copy for online_host_test.py. It waits after the last choice of
   base, just before the first real bind, until all copies are there. With
   the word "again" it tries for its ports until it has them, as the game
   does while its link is closed, and says so. With the word "bases" it is no
   copy, and prints the bases that online_native_test.cpp's checks would
   take. */
#include <stdio.h>
#include <string.h>
#include <poll.h>
#include <unistd.h>

#include "online_host.h"

/* the ports in the order the game and the probes ask for them; the first
   one that is refused ends the try, but for the probes' own */
static int take_ports(unsigned int base)
{
	static const unsigned int ports[] = { 1002, 1000, 1001, 1005, 1006 };
	int sockets[5], refused = 0;
	unsigned int i, k;
	for (i = 0; i < sizeof(ports) / sizeof(ports[0]) && refused < 2; i++)
	{
		struct port_net_address any;
		sockets[i] = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
		memset(&any, 0, sizeof(any));
		any.family = PORT_NET_FAMILY_IPV4;
		any.port[0] = (unsigned char)((base + ports[i]) >> 8);
		any.port[1] = (unsigned char)(base + ports[i]);
		if (sockets[i] < 0 || port_net_bind(sockets[i], &any))
		{
			port_net_report_bind(ports[i], &any);
			refused += i ? 2 : 1;
		}
	}
	for (k = 0; refused && k < i; k++)
		port_net_close(sockets[k]);
	return refused ? -1 : 0;
}

static int again(void)
{
	unsigned int base, tries;
	for (tries = 1; ; tries++)
	{
		port_net_reload();
		if (port_net_title(NULL, &base))
			return 1;
		if (take_ports(base) == 0)
			break;
		if (tries == 30)
		{
			puts("refused");
			fflush(stdout);
		}
		poll(NULL, 0, 20);
	}
	printf("%u\n", base);
	fflush(stdout);
	return getchar() == EOF;
}

/* online_native_test_host.c's */
int port_test_free_base(unsigned int *base);

static int bases(void)
{
	unsigned int base, i;
	for (i = 0; i < 40; i++)
	{
		if (port_test_free_base(&base))
			return 1;
		printf("%u\n", base);
	}
	return 0;
}

int main(int argc, char **argv)
{
	unsigned int first, base;
	alarm(30);
	if (argc > 1 && strcmp(argv[1], "bases") == 0)
		return bases();
	if (argc > 1 && strcmp(argv[1], "again") == 0)
		return again();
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

	if (take_ports(base))
		return 1;
	/* A fresh read must not take our own sockets for another copy's. */
	port_net_reload();
	if (port_net_title(NULL, &base) || base != first)
		return 1;
	puts("bound");
	fflush(stdout);
	return getchar() == EOF;
}
