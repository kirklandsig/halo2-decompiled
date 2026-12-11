/* port: checks the native networking (online_native.cpp) on the loopback
   interface, calling it the way the game's callers do: the transport's
   datagram endpoints (UDP and the voice-and-data kind), a TCP connection
   made without blocking and watched with select as
   transport_endpoint_test_connection 0xb52b0 watches it, the reasons
   WSAGetLastError gives, and the key and connection calls. Built as a game
   file is built, so every call goes through the decorated name a game
   object uses; online_native_test_host.c plays the far end of the TCP
   connection. build_test.py --native builds, links and runs it; it prints
   one line per failed check and exits nonzero on any. */

#ifdef PORT_ONLINE_NATIVE

#include "xtl_net.h"
#include <stdio.h>
#include <string.h>

extern "C" {
int __attribute__((cdecl)) port_test_free_udp_port(unsigned short *port);
int __attribute__((cdecl)) port_test_listen(unsigned short *port);
int __attribute__((cdecl)) port_test_accept(int listener);
int __attribute__((cdecl)) port_test_echo(int s);
int __attribute__((cdecl)) port_test_close(int s);
}

static int failures;
static int checks;

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL: %s\n", what);
	}
}

/* the game's socket address (unknown_0b4da0.cpp's s_socket_address) */
struct test_socket_address
{
	short family;
	WORD port;
	DWORD ipv4_address;
	WORD ipv6_address[8];
	DWORD scope;
};

/* as transport_address_to_socket_address 0xb5470 builds an IPv4 one */
static test_socket_address test_ipv4(DWORD address, WORD port)
{
	test_socket_address result;
	memset(&result, 0, sizeof(result));
	result.family = AF_INET;
	result.port = htons(port);
	result.ipv4_address = htonl(address);
	return result;
}

static const DWORD test_loopback = 0x7f000001UL;

/* neither of the two reasons the game tests, and not 0 */
static bool other_reason(void)
{
	int reason = WSAGetLastError();
	return reason != 0 && reason != WSAEWOULDBLOCK && reason != WSAEHOSTUNREACH;
}

/* waits up to about milliseconds for s to be readable; select's first
   argument is 0, as the game passes it */
static bool wait_readable(long s, int milliseconds)
{
	fd_set read_set;
	memset(&read_set, 0, sizeof(read_set));
	FD_SET(s, &read_set);
	timeval timeout = { milliseconds / 1000, (milliseconds % 1000) * 1000 };
	return select(0, &read_set, NULL, NULL, &timeout) == 1 && FD_ISSET(s, &read_set);
}

/* transport_endpoint_test_connection 0xb52b0's test, as it makes it, but
   waiting up to milliseconds between looks: 1 when the connection is
   made, -1 when it failed, 0 when it is still being made */
static int test_connection(long s, int milliseconds)
{
	for (int waited = 0; waited <= milliseconds; waited += 10)
	{
		fd_set write_set;
		fd_set error_set;
		memset(&write_set, 0, sizeof(write_set));
		memset(&error_set, 0, sizeof(error_set));
		timeval timeout = { 0, 10000 };
		FD_SET(s, &write_set);
		FD_SET(s, &error_set);
		if (select(0, NULL, &write_set, &error_set, &timeout) == -1)
			return -1;
		if (FD_ISSET(s, &error_set))
			return -1;
		if (FD_ISSET(s, &write_set))
			return 1;
	}
	return 0;
}

static long nonblocking_socket(int family, int type, int protocol)
{
	long s = socket(family, type, protocol);
	DWORD argument = 1;
	if (s != -1 && ioctlsocket(s, FIONBIO, &argument) != 0)
	{
		closesocket(s);
		s = -1;
	}
	return s;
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
	LONG one = 1;
	check(setsockopt(a, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one)) == 0, "SO_BROADCAST set");
	LONG value = 0;
	int length = sizeof(value);
	check(getsockopt(a, SOL_SOCKET, SO_BROADCAST, (char *)&value, &length) == 0 && value != 0 && length == 4, "SO_BROADCAST reads back");
	value = 0;
	length = sizeof(value);
	check(getsockopt(a, SOL_SOCKET, SO_RCVBUF, (char *)&value, &length) == 0 && value > 0 && length == 4, "SO_RCVBUF is not 0");
	check(setsockopt(a, SOL_SOCKET, SO_REUSEADDR, (const char *)&one, sizeof(one)) == 0, "SO_REUSEADDR set");
	check(setsockopt(a, SOL_SOCKET, 0x4001, (const char *)&value, sizeof(value)) == -1 && other_reason(), "option 0x4001: no host counterpart");
	check(setsockopt(a, SOL_SOCKET, SO_LINGER, (const char *)&one, sizeof(one)) == -1 && other_reason(), "SO_LINGER is not taken");
	check(setsockopt(a, 0, SO_BROADCAST, (const char *)&one, sizeof(one)) == -1 && other_reason(), "only SOL_SOCKET");

	test_socket_address any = test_ipv4(0, port_a);
	test_socket_address here_b = test_ipv4(test_loopback, port_b);
	test_socket_address to_a = test_ipv4(test_loopback, port_a);
	check(bind(a, (const sockaddr *)&any, 0x10) == 0, "bind to any address");
	check(bind(b, (const sockaddr *)&here_b, 0x10) == 0, "bind to the loopback address");

	/* function_b5060 0xb5060: nothing there yet is "try again" (-2) */
	char buffer[64];
	union { char bytes[0x1c]; test_socket_address address; } from;
	memset(&from, 0, sizeof(from));
	int from_length = sizeof(from);
	check(recvfrom(a, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 &&
		WSAGetLastError() == WSAEWOULDBLOCK, "recvfrom with nothing there: WSAEWOULDBLOCK");

	/* function_b5110 0xb5110 sends; function_b5060 reads and keeps the sender */
	static const char message[] = "system link";
	check(sendto(b, message, 11, 0, (const sockaddr *)&to_a, 0x10) == 11, "sendto: all 11 bytes");
	check(wait_readable(a, 2000), "select: the datagram is there");
	memset(buffer, 0, sizeof(buffer));
	memset(&from, 0xcc, sizeof(from));
	from_length = sizeof(from);
	int read = recvfrom(a, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length);
	check(read == 11 && memcmp(buffer, message, 11) == 0, "recvfrom: the datagram");
	check(from_length == 0x10 && from.address.family == AF_INET && from.address.port == htons(port_b) &&
		from.address.ipv4_address == htonl(test_loopback), "recvfrom: the sender, as the console writes it");
	check(recv(a, buffer, sizeof(buffer), 0) == -1 && WSAGetLastError() == WSAEWOULDBLOCK, "recv: nothing more");

	/* the other way, from the socket bound to any address */
	test_socket_address to_b = test_ipv4(test_loopback, port_b);
	check(sendto(a, message, 6, 0, (const sockaddr *)&to_b, 0x10) == 6 && wait_readable(b, 2000) &&
		recvfrom(b, buffer, sizeof(buffer), 0, NULL, NULL) == 6, "sendto and recvfrom with no sender asked for");

	check(sendto(b, message, 4, 1, (const sockaddr *)&to_a, 0x10) == -1 && other_reason(), "flags other than 0 are not taken");
	check(sendto(b, message, 4, 0, (const sockaddr *)&to_a, 8) == -1 && other_reason(), "a short address is not taken");
	check(closesocket(a) == 0 && closesocket(b) == 0, "closesocket");
	check(closesocket(a) == -1 && other_reason(), "closesocket on a closed socket fails");
	check(socket(AF_INET, SOCK_STREAM, IPPROTO_UDP) == -1 && other_reason(), "a kind the game never asks for");
	check(socket(-1, SOCK_DGRAM, IPPROTO_UDP) == -1 && other_reason(), "family NONE (function_b53e0) fails");

	/* IPv6 (0x17, 0x1c bytes), when the host has the loopback address */
	long v6 = nonblocking_socket(0x17, SOCK_DGRAM, IPPROTO_UDP);
	if (v6 == -1)
	{
		printf("note: no IPv6 sockets on this host; IPv6 checks skipped\n");
		return;
	}
	test_socket_address six;
	memset(&six, 0, sizeof(six));
	six.family = 0x17;
	six.ipv6_address[7] = htons(1);
	if (bind(v6, (const sockaddr *)&six, 0x1c) != 0)
	{
		printf("note: no IPv6 loopback address on this host; IPv6 checks skipped\n");
		closesocket(v6);
		return;
	}
	/* the port the host chose is not known to the game's calls, so send to
	   a second socket on a free port */
	long v6b = nonblocking_socket(0x17, SOCK_DGRAM, IPPROTO_UDP);
	unsigned short port_6 = 0;
	check(port_test_free_udp_port(&port_6) == 0, "free port for IPv6");
	six.port = htons(port_6);
	check(v6b != -1 && bind(v6b, (const sockaddr *)&six, 0x1c) == 0, "IPv6 bind");
	check(sendto(v6, message, 5, 0, (const sockaddr *)&six, 0x1c) == 5 && wait_readable(v6b, 2000), "IPv6 sendto");
	memset(&from, 0, sizeof(from));
	from_length = sizeof(from);
	check(recvfrom(v6b, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == 5 &&
		from_length == 0x1c && from.address.family == 0x17 && from.address.ipv6_address[7] == htons(1),
		"IPv6 recvfrom: 0x1c bytes, family 0x17");
	from_length = 0x10;
	check(sendto(v6, message, 5, 0, (const sockaddr *)&six, 0x1c) == 5 && wait_readable(v6b, 2000) &&
		recvfrom(v6b, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 && other_reason(),
		"IPv6 sender in a 0x10-byte buffer fails");
	closesocket(v6b);
	closesocket(v6);
}

static void streams(void)
{
	/* function_b51b0 0xb51b0: non-blocking, then connect; 0 is made at
	   once, WSAEWOULDBLOCK is still being made, anything else failed */
	unsigned short port = 0;
	int listener = port_test_listen(&port);
	check(listener >= 0, "a listener on the loopback interface");
	long s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	check(s != -1, "TCP socket, non-blocking");
	test_socket_address to = test_ipv4(test_loopback, port);
	int result = connect(s, (const sockaddr *)&to, 0x10);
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

	/* the far end goes away: function_b4fa0 0xb4fa0 reads 0, and writing
	   fails without stopping the program */
	s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	result = connect(s, (const sockaddr *)&to, 0x10);
	check(test_connection(s, 2000) == 1, "second connection made");
	far = port_test_accept(listener);
	port_test_close(far);
	check(wait_readable(s, 2000) && recv(s, buffer, sizeof(buffer), 0) == 0, "recv after the far end closed: 0");
	int sent = 0;
	for (int i = 0; i < 50 && sent != -1; i++)
	{
		sent = send(s, "x", 1, 0);
		wait_readable(s, 20);
	}
	check(sent == -1 && other_reason(), "send to a closed connection fails (and the program goes on)");
	closesocket(s);

	/* nothing listening: the connection fails at once, or select puts it
	   in the error set */
	port_test_close(listener);
	s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	result = connect(s, (const sockaddr *)&to, 0x10);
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

static void keys(void)
{
	XNKID kid, kid2;
	XNKEY key, key2;
	memset(&kid, 0, sizeof(kid));
	memset(&key, 0, sizeof(key));
	check(XNetCreateKey(&kid, &key) == 0, "XNetCreateKey");
	check(XNetCreateKey(&kid2, &key2) == 0, "XNetCreateKey again");
	BYTE any = 0;
	for (int i = 0; i < 8; i++) any |= kid.ab[i];
	for (int i = 0; i < 16; i++) any |= key.ab[i];
	check(any != 0, "a key is not all zero");
	check(memcmp(&kid, &kid2, sizeof(kid)) != 0 && memcmp(&key, &key2, sizeof(key)) != 0, "two keys differ");

	/* transport_security_create_key 0x7a8a0 marks a system link key */
	kid.ab[0] = (BYTE)((kid.ab[0] & 0xf) | XNET_XNKID_SYSTEM_LINK);
	check(XNetRegisterKey(&kid, &key) == 0, "XNetRegisterKey");
	check(XNetRegisterKey(&kid, &key) == 0, "the same key twice (two of the game's entries)");
	check(XNetUnregisterKey(&kid) == 0, "XNetUnregisterKey, first");
	check(XNetUnregisterKey(&kid) == 0, "XNetUnregisterKey, second");
	check(XNetUnregisterKey(&kid) != 0, "XNetUnregisterKey of a key not registered");

	/* 8 keys (function_8d840's count), not 9 */
	XNKID kids[9];
	XNKEY keys9[9];
	bool all = true;
	for (int i = 0; i < 9; i++)
	{
		memset(&kids[i], i + 1, sizeof(kids[i]));
		memset(&keys9[i], i + 1, sizeof(keys9[i]));
	}
	for (int i = 0; i < 8; i++)
		all = all && XNetRegisterKey(&kids[i], &keys9[i]) == 0;
	check(all, "8 keys registered");
	check(XNetRegisterKey(&kids[8], &keys9[8]) != 0, "a 9th is refused");
	check(XNetUnregisterKey(&kids[3]) == 0 && XNetRegisterKey(&kids[8], &keys9[8]) == 0, "released room is reused");
	all = true;
	for (int i = 0; i < 9; i++)
		if (i != 3)
			all = all && XNetUnregisterKey(&kids[i]) == 0;
	check(all, "every key released");
	check(XNetRegisterKey(NULL, &key) != 0 && XNetUnregisterKey(NULL) != 0 && XNetCreateKey(NULL, NULL) != 0, "no key: fails");
}

static void connections(void)
{
	IN_ADDR in;
	in.s_addr = htonl(test_loopback);
	check(XNetConnect(in) == 0, "XNetConnect: nothing to set up");
	check(XNetGetConnectStatus(in) == 2, "connected (the state function_0785d0 accepts)");
}

int __cdecl main(void)
{
	WSADATA data;
	memset(&data, 0xab, sizeof(data));
	check(WSAStartup(MAKEWORD(2, 0), &data) == 0 && data.port_unused00 == 0, "WSAStartup: 0, data cleared");
	datagrams();
	streams();
	keys();
	connections();
	check(WSACleanup() == 0, "WSACleanup");
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}

#endif
