/* port: the native test's part about the game's sockets: datagrams, on IPv6 too,
   and connections. online_native_test.cpp includes this file and nothing else
   does. */
#ifndef PORT_ONLINE_ONLINE_NATIVE_TEST_SOCKETS_H
#define PORT_ONLINE_ONLINE_NATIVE_TEST_SOCKETS_H

static const char test_ipv6_text[] = "over ";
static const int test_ipv6_length = sizeof(test_ipv6_text) - 1;

/* Return true if the whole datagram was sent and the receiver became readable. */
static bool send_over_ipv6(long sender, long receiver, const test_socket_address &to)
{
	return sendto(sender, test_ipv6_text, test_ipv6_length, 0, (const sockaddr *)&to, test_ipv6_size) == test_ipv6_length &&
		wait_readable(receiver, 2000);
}

/* Test IPv6 datagrams where the host has an IPv6 loopback address. */
static void datagrams_on_ipv6(void)
{
	long v6 = nonblocking_socket(test_ipv6_family, SOCK_DGRAM, IPPROTO_UDP);
	if (v6 == -1)
	{
		printf("note: no IPv6 sockets on this host; IPv6 checks skipped\n");
		return;
	}
	test_socket_address six;
	memset(&six, 0, sizeof(six));
	six.family = test_ipv6_family;
	six.ipv6_address[7] = htons(1);
	if (bind(v6, (const sockaddr *)&six, test_ipv6_size) != 0)
	{
		printf("note: no IPv6 loopback address on this host; IPv6 checks skipped\n");
		closesocket(v6);
		return;
	}
	/* the port the host chose is not known to the game's calls, so send to
	   a second socket on a free port */
	long v6b = nonblocking_socket(test_ipv6_family, SOCK_DGRAM, IPPROTO_UDP);
	unsigned short port_6 = 0;
	check(port_test_free_udp_port(&port_6) == 0, "free port for IPv6");
	six.port = htons(port_6);
	check(v6b != -1 && bind(v6b, (const sockaddr *)&six, test_ipv6_size) == 0, "IPv6 bind");
	check(send_over_ipv6(v6, v6b, six), "IPv6 sendto");
	char buffer[64];
	test_socket_address from;
	memset(&from, 0, sizeof(from));
	int from_length = sizeof(from);
	check(recvfrom(v6b, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == test_ipv6_length &&
		memcmp(buffer, test_ipv6_text, test_ipv6_length) == 0 &&
		from_length == test_ipv6_size && from.family == test_ipv6_family && from.ipv6_address[7] == htons(1),
		"IPv6 recvfrom: 0x1c bytes, family 0x17");
	from_length = test_ipv4_size;
	check(send_over_ipv6(v6, v6b, six) &&
		recvfrom(v6b, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 && other_reason(),
		"IPv6 sender in a 0x10-byte buffer fails");
	closesocket(v6b);
	closesocket(v6);
}

static const char test_words[] = "system link";
static const int test_words_length = sizeof(test_words) - 1;

/* a read with nothing to read: "try again", with either call */
static bool nothing_there(long s)
{
	char buffer[64];
	return recvfrom(s, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK &&
		recv(s, buffer, sizeof(buffer), 0) == -1 && WSAGetLastError() == WSAEWOULDBLOCK;
}

/* Check the socket options that the port takes and those it refuses. The game
   does set 0x4001. It has no host counterpart, and its one caller,
   transport_endpoint_begin_connection 0xb51b0, ignores the result. */
static void datagram_options(long s)
{
	LONG one = 1, value = 0;
	int length = sizeof(value);
	check(setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one)) == 0, "SO_BROADCAST set");
	check(getsockopt(s, SOL_SOCKET, SO_BROADCAST, (char *)&value, &length) == 0 && value != 0 && length == 4, "SO_BROADCAST reads back");
	value = 0;
	length = sizeof(value);
	check(getsockopt(s, SOL_SOCKET, SO_RCVBUF, (char *)&value, &length) == 0 && value > 0 && length == 4, "SO_RCVBUF is not 0");
	check(setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one)) == 0, "SO_REUSEADDR set");
	check(setsockopt(s, SOL_SOCKET, 0x4001, (const char *)&value, sizeof(value)) == -1 && other_reason(), "option 0x4001: no host counterpart");
	check(setsockopt(s, SOL_SOCKET, SO_LINGER, (const char *)&one, sizeof(one)) == -1 && other_reason(), "SO_LINGER is not taken");
	check(setsockopt(s, 0, SO_BROADCAST, (const char *)&one, sizeof(one)) == -1 && other_reason(), "only SOL_SOCKET");
}

/* Send test_words from socket b to socket a and read them into a room of so
   many bytes. Check the bytes, the sender as the console writes it, and that
   nothing more comes. b is bound to the loopback address and port_b. What is
   longer than the room is cut off, on every host (online_host.h). what names
   the check of the bytes. */
static void datagram_read(long a, long b, unsigned short port_b, const test_socket_address *to_a, int room, const char *what)
{
	char buffer[64];
	test_socket_address from;
	int from_length = sizeof(from);
	check(sendto(b, test_words, test_words_length, 0, (const sockaddr *)to_a, test_ipv4_size) == test_words_length,
		"sendto: the whole datagram");
	check(wait_readable(a, 2000), "select: the datagram is there");
	memset(buffer, 0, sizeof(buffer));
	memset(&from, 0xcc, sizeof(from));
	int read = recvfrom(a, buffer, room, 0, (sockaddr *)&from, &from_length);
	int expected = room < test_words_length ? room : test_words_length;
	check(read == expected && memcmp(buffer, test_words, read) == 0 && buffer[read] == 0, what);
	check(from_length == test_ipv4_size && from.family == AF_INET && from.port == htons(port_b) &&
		from.ipv4_address == htonl(test_loopback), "recvfrom: the sender, as the console writes it");
	check(nothing_there(a), "recv: nothing more");
}

/* a datagram to a port nobody holds: it is sent, and the socket's next read
   finds nothing (a Windows host would fail that read with a notice of its own,
   which the host side keeps from the game); a datagram after it arrives as
   ever */
static void datagram_to_nobody(long a, long b, unsigned short port_a, unsigned short port_b)
{
	unsigned short port_c = 0;
	check(port_test_free_udp_port(&port_c) == 0 && port_c != port_a && port_c != port_b, "a port nobody holds");
	test_socket_address to_a = test_ipv4(test_loopback, port_a), to_nobody = test_ipv4(test_loopback, port_c);
	check(sendto(a, test_words, 6, 0, (const sockaddr *)&to_nobody, test_ipv4_size) == 6, "sendto a port nobody holds: sent");
	port_test_sleep(50);
	check(nothing_there(a), "the next read finds nothing, and fails no other way");
	char buffer[64];
	check(sendto(b, test_words, test_words_length, 0, (const sockaddr *)&to_a, test_ipv4_size) == test_words_length &&
		wait_readable(a, 2000) && recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == test_words_length,
		"and the next datagram arrives");
}

static void datagrams(void)
{
	/* network_link_open_endpoint 0x92ae0: bind to a port on any address,
	   no blocking, broadcast on */
	unsigned short port_a = 0, port_b = 0;
	check(port_test_free_udp_port(&port_a) == 0 && port_test_free_udp_port(&port_b) == 0, "free UDP ports");
	long a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	long b = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	check(a != -1, "UDP socket, non-blocking");
	check(b != -1, "voice-and-data socket (UDP), non-blocking");
	datagram_options(a);

	test_socket_address any = test_ipv4(0, port_a);
	test_socket_address to_a = test_ipv4(test_loopback, port_a), to_b = test_ipv4(test_loopback, port_b);
	check(bind(a, (const sockaddr *)&any, test_ipv4_size) == 0, "bind to any address");
	check(bind(b, (const sockaddr *)&to_b, test_ipv4_size) == 0, "bind to the loopback address");

	/* transport_endpoint_receive_from 0xb5060: nothing there yet is "try again" (-2) */
	check(nothing_there(a), "recvfrom with nothing there: WSAEWOULDBLOCK");
	/* transport_endpoint_send_to 0xb5110 sends; transport_endpoint_receive_from reads and keeps the sender */
	datagram_read(a, b, port_b, &to_a, 64, "recvfrom: the datagram");
	datagram_read(a, b, port_b, &to_a, 4, "recvfrom of a longer datagram into a room of 4 bytes: the first 4, and no more written");

	/* the other way, from the socket bound to any address */
	char buffer[64];
	check(sendto(a, test_words, 6, 0, (const sockaddr *)&to_b, test_ipv4_size) == 6 && wait_readable(b, 2000) &&
		recvfrom(b, buffer, sizeof(buffer), 0, NULL, NULL) == 6, "sendto and recvfrom with no sender asked for");
	datagram_to_nobody(a, b, port_a, port_b);

	check(sendto(b, test_words, 4, 1, (const sockaddr *)&to_a, test_ipv4_size) == -1 && other_reason(),
		"flags other than 0 are not taken");
	check(sendto(b, test_words, 4, 0, (const sockaddr *)&to_a, 8) == -1 && other_reason(), "a short address is not taken");
	check(closesocket(a) == 0 && closesocket(b) == 0, "closesocket");
	check(closesocket(a) == -1 && other_reason(), "closesocket on a closed socket fails");
	check(socket(AF_INET, SOCK_STREAM, IPPROTO_UDP) == -1 && other_reason(), "a kind the game never asks for");
	check(socket(-1, SOCK_DGRAM, IPPROTO_UDP) == -1 && other_reason(), "family NONE (transport_endpoint_open_for_type) fails");
	datagrams_on_ipv6();
}

static void streams(void)
{
	/* transport_endpoint_begin_connection 0xb51b0: non-blocking, then connect;
	   0 is made at once, WSAEWOULDBLOCK is still being made, anything else
	   failed */
	unsigned short port = 0;
	int listener = port_test_listen(&port);
	check(listener >= 0, "a listener on the loopback interface");
	long s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	check(s != -1, "TCP socket, non-blocking");
	test_socket_address to = test_ipv4(test_loopback, port);
	int result = connect(s, (const sockaddr *)&to, test_ipv4_size);
	check(result == 0 || WSAGetLastError() == WSAEWOULDBLOCK, "connect: made, or being made");
	check(test_connection(s, 2000) == 1, "select: in the write set, not the error set");
	int far = port_test_accept(listener);
	check(far >= 0, "the far end accepts");

	char buffer[16];
	check(recv(s, buffer, sizeof(buffer), 0) == -1 && WSAGetLastError() == WSAEWOULDBLOCK, "recv with nothing there: WSAEWOULDBLOCK");
	check(send(s, "hello", 5, 0) == 5, "send");
	check(port_test_echo(far) == 5, "the far end echoes");
	memset(buffer, 0, sizeof(buffer));
	check(wait_readable(s, 2000) && recv(s, buffer, sizeof(buffer), 0) == 5 && memcmp(buffer, "hello", 5) == 0, "recv the echo");
	check(shutdown(s, 1) == -1 && other_reason(), "shutdown takes only 2 (both directions)");
	check(shutdown(s, 2) == 0, "shutdown, both directions");
	check(closesocket(s) == 0, "closesocket");
	port_test_close(far);

	/* the far end goes away: transport_endpoint_receive 0xb4fa0 reads 0, and
	   writing fails without stopping the program */
	s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	connect(s, (const sockaddr *)&to, test_ipv4_size);
	check(test_connection(s, 2000) == 1, "second connection made");
	far = port_test_accept(listener);
	port_test_close(far);
	check(wait_readable(s, 2000) && recv(s, buffer, sizeof(buffer), 0) == 0, "recv after the far end closed: 0");
	/* the far end's reset comes after the first send reaches it; a
	   select would not wait for it (the socket is readable from the end
	   of the stream on), so each try is a real pause apart: up to 2 s */
	int sent = 0;
	for (int i = 0; i < 100 && sent != -1; i++)
	{
		sent = send(s, "x", 1, 0);
		if (sent != -1)
			port_test_sleep(20);
	}
	check(sent == -1 && other_reason(), "send to a closed connection fails (and the program goes on)");
	closesocket(s);

	/* nothing listening: the connection fails at once, or select puts it
	   in the error set */
	port_test_close(listener);
	s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	result = connect(s, (const sockaddr *)&to, test_ipv4_size);
	bool refused;
	if (result == 0)
		refused = false;
	else if (WSAGetLastError() == WSAEWOULDBLOCK)
		refused = test_connection(s, 2000) == -1;
	else
		refused = true;
	check(refused, "a refused connection is never reported made");
	closesocket(s);
}

#endif
