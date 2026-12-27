/* port: the native test's part about the worse link that tests ask for
   (PORT_ONLINE_LAG). online_native_test.cpp includes this file and nothing else
   does. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_LAG_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_LAG_H

static struct
{
	long a, b;                             /* two datagram sockets; b sends to a */
	test_socket_address to_a;
} lag_test;

/* the link as PORT_ONLINE_LAG has it */
static void lag_of(const char *setting)
{
	XNetStartupParams parameters = test_parameters();
	port_test_setenv("PORT_ONLINE_LAG", setting);
	XNetStartup(&parameters);
}

/* a delay alone: nothing before it, everything in order after it. By the test's clock, and
   then a wait by the PC's */
static void lag_delay(void)
{
	port_net_lag before, after;
	char buffer[64];
	lag_of("60");
	port_net_lag_counts(&before);
	port_test_clock(1);
	for (int i = 0; i < 5; i++)
	{
		buffer[0] = (char)i;
		sendto(lag_test.b, buffer, 8 + i, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	}
	bool early = wait_readable(lag_test.a, 0);
	port_test_sleep(59);
	check(!early && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK, "lag: a datagram that came is not there before its delay (WSAEWOULDBLOCK)");
	port_test_sleep(1);
	check(wait_readable(lag_test.a, 0), "lag: and is there when it is over");
	bool order = true;
	for (int i = 0; i < 5; i++)
		order = recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 8 + i && buffer[0] == (char)i && order;
	port_net_lag_counts(&after);
	check(order && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == -1, "lag: then all five come whole and in order");
	check(after.read - before.read == 5 && after.dropped == before.dropped && after.overtaking == before.overtaking, "lag: and are counted");
	port_test_clock(0);
	/* (a select that slept to its own end would take a minute) */
	unsigned int sent = port_net_milliseconds();
	sendto(lag_test.b, buffer, 1, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	bool waited = wait_readable(lag_test.a, 60000);
	unsigned int took = port_net_milliseconds() - sent;
	check(waited && took >= 60 && took < 30000 && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 1, "lag: select waits for the delay");
}

/* Check that some datagrams arrive out of order and none are lost.
   Each waits 5 milliseconds plus a random 0 to 40 milliseconds. */
static void lag_jitter(void)
{
	port_net_lag before, after;
	char buffer[64];
	lag_of("5,40");
	port_net_lag_counts(&before);
	int seen = 0, behind = 0, last = -1;
	unsigned int mask = 0;
	for (int i = 0; i < 30; i++)
	{
		buffer[0] = (char)i;
		sendto(lag_test.b, buffer, 1, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	}
	for (int i = 0; i < 100 && seen < 30; i++)
	{
		port_test_sleep(2);
		while (recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 1)
		{
			behind += buffer[0] < last;
			last = buffer[0];
			mask |= 1u << buffer[0];
			seen++;
		}
	}
	port_net_lag_counts(&after);
	check(seen == 30 && mask == 0x3fffffff && after.dropped == before.dropped, "lag: with jitter every datagram comes, once");
	check(behind > 0 && after.overtaking > before.overtaking, "lag: and some overtake earlier ones");
}

/* Replace the receiver and return true if it bound to the same address. */
static bool lag_reopen_receiver(void)
{
	closesocket(lag_test.a);
	lag_test.a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	return bind(lag_test.a, (const sockaddr *)&lag_test.to_a, 0x10) == 0;
}

/* loss: about the part asked for; a closed socket keeps nothing */
static void lag_loss(void)
{
	port_net_lag before, after;
	char buffer[64];
	lag_of("0,0,300");
	port_net_lag_counts(&before);
	int seen = 0;
	for (int i = 0; i < 1000; i++)
	{
		sendto(lag_test.b, buffer, 1, 0, (const sockaddr *)&lag_test.to_a, 0x10);
		while (recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 1)
			seen++;
	}
	port_net_lag_counts(&after);
	check(after.read - before.read == 1000 && seen == (int)(1000 - (after.dropped - before.dropped)) && seen > 600 && seen < 800,
		"lag: 300 in a thousand are dropped, the rest come");
	lag_of("20");
	sendto(lag_test.b, buffer, 1, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL);
	check(lag_reopen_receiver() && !wait_readable(lag_test.a, 60), "lag: what a closed socket had kept is gone");
}

/* Check that the delay queue holds at most 4,096 datagrams. The rest
   wait in the host's socket buffer. Check that closing the socket
   frees room for datagrams on its replacement. */
static void lag_most(void)
{
	port_net_lag before, after;
	char buffer[64];
	lag_of("9000");
	port_net_lag_counts(&before);
	for (int i = 0; i < 5000; i++)
	{
		sendto(lag_test.b, buffer, 1, 0, (const sockaddr *)&lag_test.to_a, 0x10);
		if (i % 50 == 49)
			wait_readable(lag_test.a, 0);
	}
	port_net_lag_counts(&after);
	check(after.read - before.read == 4096 && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK,
		"lag: of 5,000 datagrams it keeps 4,096 (WSAEWOULDBLOCK until one is due)");
	check(lag_reopen_receiver(), "lag: the socket closed and made anew");
	lag_of("20");
	sendto(lag_test.b, buffer, 5, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	check(wait_readable(lag_test.a, 2000) && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 5, "lag: and it keeps datagrams again");
}

/* a setting that does not read whole, and none */
static void lag_not_set(void)
{
	port_net_lag before, after;
	char buffer[64];
	static const char *const settings[] = { "a", "20,", "20,10,2000", "1,2,3,4", NULL };
	bool plain = true;
	for (unsigned i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
	{
		lag_of(settings[i]);
		port_net_lag_counts(&before);
		sendto(lag_test.b, buffer, 3, 0, (const sockaddr *)&lag_test.to_a, 0x10);
		plain = wait_readable(lag_test.a, 2000) && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 3 && plain;
		port_net_lag_counts(&after);
		plain = after.read == before.read && plain;
	}
	check(plain, "lag: without the setting, or with one that does not read, the link is the host's own");
}

/* the worse link (PORT_ONLINE_LAG, online_host.h): the same calls as
   datagrams(), with every datagram kept back, some overtaking others, or
   some dropped */
static void lag(void)
{
	unsigned short port_a = 0, port_b = 0;
	port_test_free_udp_port(&port_a);
	port_test_free_udp_port(&port_b);
	lag_test.a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	lag_test.b = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	lag_test.to_a = test_ipv4(test_loopback, port_a);
	test_socket_address here_b = test_ipv4(test_loopback, port_b);
	check(bind(lag_test.a, (const sockaddr *)&lag_test.to_a, 0x10) == 0 && bind(lag_test.b, (const sockaddr *)&here_b, 0x10) == 0,
		"lag: two datagram sockets");
	lag_delay();
	lag_jitter();
	lag_loss();
	lag_most();
	lag_not_set();
	closesocket(lag_test.a);
	closesocket(lag_test.b);
}

#endif
