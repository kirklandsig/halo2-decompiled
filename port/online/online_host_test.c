/* port: a program that plays one copy of the game for online_host_test.py.
   It chooses its port base, prints it and waits for a newline. So the script
   can start all copies before the first real bind. Then it binds its ports,
   prints "bound" and waits for another newline to end.
   With the word "again" it tries for its ports until it has them, as the game
   does while its link is closed. It prints "refused" after 30 tries, and the
   base once it has the ports. With the word "bases" it is no copy, and prints
   the bases that online_native_test.cpp's checks would take. */
#include <stdio.h>
#include <string.h>
#include <poll.h>
#include <unistd.h>

#include "online_bytes.h"
#include "online_host.h"

/* Bind the port's own probe port, then the game's four ports in the order
   the game opens them. Return 0 with all of them bound and left open. On any
   failure close every socket tried and return -1. Each refusal is reported.
   It stops the attempt unless it was the probe port. */
static int take_ports(unsigned int base)
{
	enum { probe_port = 1002 };
	static const unsigned int ports[] = { probe_port, PORT_NET_PORT_FIRST, 1001, 1005, PORT_NET_PORT_LAST };
	enum { port_count = sizeof(ports) / sizeof(ports[0]) };
	int sockets[port_count], failed = 0;
	unsigned int i, count = 0;
	while (count < port_count)
	{
		struct port_net_address any;
		unsigned int port = ports[count];
		int s = port_net_socket(PORT_NET_FAMILY_IPV4, PORT_NET_DATAGRAM);
		sockets[count++] = s;
		memset(&any, 0, sizeof(any));
		any.family = PORT_NET_FAMILY_IPV4;
		port_write_be16(any.port, base + port);
		if (s < 0 || port_net_bind(s, &any))
		{
			port_net_report_bind(port, &any);
			failed = 1;
			if (port != probe_port)
				break;
		}
	}
	if (!failed)
		return 0;
	for (i = 0; i < count; i++)
		port_net_close(sockets[i]);
	return -1;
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

/* Print one base per line for free_bases() in online_host_test.py. */
static int bases(void)
{
	enum { BASE_SAMPLE_COUNT = 40 }; /* Must match BASE_SAMPLE_COUNT in online_host_test.py. */
	unsigned int base, i;
	for (i = 0; i < BASE_SAMPLE_COUNT; i++)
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
