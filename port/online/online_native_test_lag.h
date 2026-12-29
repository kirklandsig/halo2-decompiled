/* port: the native test's part about the worse link that tests ask for
   (PORT_ONLINE_LAG). online_native_test.cpp includes this file and nothing else
   does. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_LAG_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_LAG_H

static struct
{
	long receiver, sender;
	test_socket_address receiver_address;
} lag_test;

/* Send one datagram to the socket whose delivery times the test checks. */
static void send_datagram(const char *buffer, int length)
{
	sendto(lag_test.sender, buffer, length, 0, (const sockaddr *)&lag_test.receiver_address, test_ipv4_size);
}

/* Read one datagram without asking for the sender and return the byte count or error. */
static int receive_datagram(char *buffer, int size)
{
	return recvfrom(lag_test.receiver, buffer, size, 0, NULL, NULL);
}

/* Set PORT_ONLINE_LAG, or remove it for NULL, and restart the network so that
   the port reads it again. The setting is "DELAY,JITTER,LOSS": two times in
   milliseconds and the datagrams dropped per thousand. The last one or two may
   be left out, as 0 (online_host.h). */
static void set_lag(const char *setting)
{
	port_test_setenv("PORT_ONLINE_LAG", setting);
	restart_xnet();
}

/* Check a delay of 60 milliseconds alone. Nothing comes before it is over, and
   then everything comes in order. This part goes by the test's clock. After it,
   check by the PC's clock that select waits for the delay. */
static void lag_delay(void)
{
	port_net_lag before, after;
	char buffer[64];
	set_lag("60");
	port_net_lag_counts(&before);
	port_test_clock(1);
	for (int i = 0; i < 5; i++)
	{
		buffer[0] = (char)i;
		send_datagram(buffer, 8 + i);
	}
	bool early = wait_readable(lag_test.receiver, 0);
	port_test_sleep(59);
	check(!early && receive_datagram(buffer, sizeof(buffer)) == -1 && WSAGetLastError() == WSAEWOULDBLOCK,
		"lag: a datagram that came is not there before its delay (WSAEWOULDBLOCK)");
	port_test_sleep(1);
	check(wait_readable(lag_test.receiver, 0), "lag: and is there when it is over");
	bool order = true;
	for (int i = 0; i < 5; i++)
		order = receive_datagram(buffer, sizeof(buffer)) == 8 + i && buffer[0] == (char)i && order;
	port_net_lag_counts(&after);
	check(order && receive_datagram(buffer, sizeof(buffer)) == -1, "lag: then all five come whole and in order");
	check(after.read - before.read == 5 && after.dropped == before.dropped && after.overtaking == before.overtaking, "lag: and are counted");
	port_test_clock(0);
	/* (a select that slept to its own end would take a minute) */
	unsigned int sent = port_net_milliseconds();
	send_datagram(buffer, 1);
	bool waited = wait_readable(lag_test.receiver, 60000);
	unsigned int took = port_net_milliseconds() - sent;
	check(waited && took >= 60 && took < 30000 && receive_datagram(buffer, sizeof(buffer)) == 1,
		"lag: select waits for the delay");
}

/* Check that some datagrams arrive out of order and none are lost.
   Each waits 5 milliseconds plus a random 0 to 40 milliseconds. */
static void lag_jitter(void)
{
	const int datagrams = 30;
	const unsigned int expected_mask = (1u << datagrams) - 1;
	port_net_lag before, after;
	char buffer[64];
	set_lag("5,40");
	port_net_lag_counts(&before);
	int seen = 0, behind = 0, last = -1;
	unsigned int mask = 0;
	for (int i = 0; i < datagrams; i++)
	{
		buffer[0] = (char)i;
		send_datagram(buffer, 1);
	}
	for (int i = 0; i < 100 && seen < datagrams; i++)
	{
		port_test_sleep(2);
		while (receive_datagram(buffer, sizeof(buffer)) == 1)
		{
			behind += buffer[0] < last;
			last = buffer[0];
			mask |= 1u << buffer[0];
			seen++;
		}
	}
	port_net_lag_counts(&after);
	check(seen == datagrams && mask == expected_mask && after.dropped == before.dropped,
		"lag: with jitter every datagram comes, once");
	check(behind > 0 && after.overtaking > before.overtaking, "lag: and some overtake earlier ones");
}

/* Replace the receiver and return true if it bound to the same address. */
static bool lag_reopen_receiver(void)
{
	closesocket(lag_test.receiver);
	lag_test.receiver = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	return bind(lag_test.receiver, (const sockaddr *)&lag_test.receiver_address, test_ipv4_size) == 0;
}

/* Check that a loss of 300 in a thousand drops about that many: 601 to 799 of
   1,000 datagrams come. Then check that closing a socket throws away what the
   delay still kept for it. */
static void lag_loss(void)
{
	port_net_lag before, after;
	char buffer[64];
	set_lag("0,0,300");
	port_net_lag_counts(&before);
	int seen = 0;
	for (int i = 0; i < 1000; i++)
	{
		send_datagram(buffer, 1);
		while (receive_datagram(buffer, sizeof(buffer)) == 1)
			seen++;
	}
	port_net_lag_counts(&after);
	check(after.read - before.read == 1000 && seen == (int)(1000 - (after.dropped - before.dropped)) && seen > 600 && seen < 800,
		"lag: 300 in a thousand are dropped, the rest come");
	set_lag("20");
	send_datagram(buffer, 1);
	/* nothing is due yet, but the read moves the datagram into the port's own list */
	receive_datagram(buffer, sizeof(buffer));
	check(lag_reopen_receiver() && !wait_readable(lag_test.receiver, 60), "lag: what a closed socket had kept is gone");
}

/* Check that the delay queue holds at most 4,096 datagrams. The rest
   wait in the host's socket buffer. Check that closing the socket
   frees room for datagrams on its replacement. */
static void lag_queue_capacity(void)
{
	port_net_lag before, after;
	char buffer[64];
	set_lag("9000");
	port_net_lag_counts(&before);
	for (int i = 0; i < 5000; i++)
	{
		send_datagram(buffer, 1);
		/* after every 50 datagrams, a look moves what came into the port's own list until it fills */
		if (i % 50 == 49)
			wait_readable(lag_test.receiver, 0);
	}
	port_net_lag_counts(&after);
	check(after.read - before.read == 4096 && receive_datagram(buffer, sizeof(buffer)) == -1 && WSAGetLastError() == WSAEWOULDBLOCK,
		"lag: of 5,000 datagrams it keeps 4,096 (WSAEWOULDBLOCK until one is due)");
	check(lag_reopen_receiver(), "lag: the socket closed and made anew");
	set_lag("20");
	send_datagram(buffer, 5);
	check(wait_readable(lag_test.receiver, 2000) && receive_datagram(buffer, sizeof(buffer)) == 5,
		"lag: and it keeps datagrams again");
}

/* Check that an invalid or missing PORT_ONLINE_LAG leaves delivery
   to the host. The datagram arrives without the delay queue counting it. */
static void lag_not_set(void)
{
	port_net_lag before, after;
	char buffer[64];
	static const char *const settings[] = { "a", "20,", "20,10,2000", "1,2,3,4", NULL };
	bool plain = true;
	for (unsigned i = 0; i < sizeof(settings) / sizeof(settings[0]); i++)
	{
		set_lag(settings[i]);
		port_net_lag_counts(&before);
		send_datagram(buffer, 3);
		plain = wait_readable(lag_test.receiver, 2000) && receive_datagram(buffer, sizeof(buffer)) == 3 && plain;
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
	unsigned short receiver_port = 0, sender_port = 0;
	port_test_free_udp_port(&receiver_port);
	port_test_free_udp_port(&sender_port);
	lag_test.receiver = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	lag_test.sender = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	lag_test.receiver_address = test_ipv4(test_loopback, receiver_port);
	test_socket_address sender_address = test_ipv4(test_loopback, sender_port);
	check(bind(lag_test.receiver, (const sockaddr *)&lag_test.receiver_address, test_ipv4_size) == 0 &&
		bind(lag_test.sender, (const sockaddr *)&sender_address, test_ipv4_size) == 0,
		"lag: two datagram sockets");
	lag_delay();
	lag_jitter();
	lag_loss();
	lag_queue_capacity();
	lag_not_set();
	closesocket(lag_test.receiver);
	closesocket(lag_test.sender);
}

#endif
