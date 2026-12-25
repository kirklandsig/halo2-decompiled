/* port: checks the native networking (online_native.cpp) on the loopback
   interface, calling it the way the game's callers do: start-up as
   transport_start_network_libraries 0x8d840 makes it, the transport's datagram endpoints (UDP
   and the voice-and-data kind), a TCP connection made without blocking and
   watched with select as transport_endpoint_test_connection 0xb52b0
   watches it, the reasons WSAGetLastError gives, the key, address and
   connection calls, a peer's datagrams between two processes (a session's
   host and a client joining it, each with its own port base) with the
   host finding the client's console address and key as transport_security_resolve_address
   0x7ab60 does, quality-of-service probes (in one process and between
   the two) read as network_qos.cpp reads them, what a stranger on the
   network can send (made-up senders, answers to probes nobody asked it,
   more than the game can read: outsiders), probes on a network that loses
   datagrams, the link going down, and
   the voice engine driven as network_voice.cpp drives it, with the
   scripted headset at both ends of one process. Built as a game file is built,
   so every call goes through the decorated name a game object uses;
   online_native_test_host.c plays the far end of the TCP connection and
   sets the port's settings. build_test.py --native builds, links and runs
   it; it prints one line per failed check and exits nonzero on any. */

#ifdef PORT_ONLINE_NATIVE

#include "xhv.h"   /* xonline.h comes with it */
#include "online_host.h"   /* the headset's push to talk and what was heard */
#include <stdio.h>
#include <string.h>

extern "C" {
int __attribute__((cdecl)) port_test_free_udp_port(unsigned short *port);
int __attribute__((cdecl)) port_test_listen(unsigned short *port);
int __attribute__((cdecl)) port_test_accept(int listener);
int __attribute__((cdecl)) port_test_echo(int s);
int __attribute__((cdecl)) port_test_close(int s);
int __attribute__((cdecl)) port_test_send_raw(unsigned short port, const void *data, int length);
int __attribute__((cdecl)) port_test_send_from(unsigned int host, unsigned short port, const void *data, int length, int times);
int __attribute__((cdecl)) port_test_interrupted_wait(int s, int milliseconds);
int __attribute__((cdecl)) port_test_codec_recovers(void);
int __attribute__((cdecl)) port_test_setenv(const char *name, const char *value);
int __attribute__((cdecl)) port_test_second(const void *state, int size);
int __attribute__((cdecl)) port_test_is_second(void *state, int size);
int __attribute__((cdecl)) port_test_wait_child(int child, int milliseconds);
void __attribute__((cdecl)) port_test_sleep(int milliseconds);
int __attribute__((cdecl)) port_test_free_base(unsigned int *base);
void __attribute__((cdecl)) port_test_exit(int code);
int __attribute__((cdecl)) port_test_speech(const char *name, int rate);
int __attribute__((cdecl)) port_test_heard(const char *spoken, const char *heard, int skip, int word, int *later, int *alike, int *loud);
int __attribute__((cdecl)) port_test_sound_size(const char *name, int skip, int *sounding);
int __attribute__((cdecl)) port_test_pitch(const char *name, int skip);
void __attribute__((cdecl)) port_test_remove(const char *name);
int __attribute__((cdecl)) port_test_thread_stacks(const char *name, unsigned long *recording, unsigned long *playing);
int __attribute__((cdecl)) port_test_overflow_run(void);
/* the tests' stand-in for the sound device's voice source
   (voice_speakers_test_stand_in.c): what the host side asked
   of the speakers */
struct port_test_speakers
{
	unsigned int routes;
	unsigned int route_talker;
	const void *route_bins;
	unsigned int enables;
	int on[20];
	unsigned int fed[20];       /* samples fed to each talker while it was on */
	unsigned int feeds;
	unsigned int last_count;
};
void PORT_NET_CALL port_test_speakers_reset(void);
const port_test_speakers *PORT_NET_CALL port_test_speakers_get(void);
}

static int failures;
static int checks;
static const char *who = "";               /* "(client) " in the second process */

static void check(bool ok, const char *what)
{
	checks++;
	if (!ok)
	{
		failures++;
		printf("FAIL: %s%s\n", who, what);
	}
}

/* the game's socket address (network_socket.cpp's s_socket_address) */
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

	/* transport_endpoint_receive_from 0xb5060: nothing there yet is "try again" (-2) */
	char buffer[64];
	union { char bytes[0x1c]; test_socket_address address; } from;
	memset(&from, 0, sizeof(from));
	int from_length = sizeof(from);
	check(recvfrom(a, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 &&
		WSAGetLastError() == WSAEWOULDBLOCK, "recvfrom with nothing there: WSAEWOULDBLOCK");

	/* transport_endpoint_send_to 0xb5110 sends; transport_endpoint_receive_from reads and keeps the sender */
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

	/* a datagram longer than the room for it: the room is filled and the
	   rest is gone, on every host (online_host.h) */
	check(sendto(b, message, 11, 0, (const sockaddr *)&to_a, 0x10) == 11 && wait_readable(a, 2000), "a datagram of 11 bytes, for a room of 4");
	memset(buffer, 0, sizeof(buffer));
	memset(&from, 0xcc, sizeof(from));
	from_length = sizeof(from);
	read = recvfrom(a, buffer, 4, 0, (sockaddr *)&from, &from_length);
	check(read == 4 && memcmp(buffer, message, 4) == 0 && buffer[4] == 0, "recvfrom: the first 4 bytes, and no more written");
	check(from_length == 0x10 && from.address.port == htons(port_b) && from.address.ipv4_address == htonl(test_loopback),
		"recvfrom: the sender of the datagram that was cut off");
	check(recv(a, buffer, sizeof(buffer), 0) == -1 && WSAGetLastError() == WSAEWOULDBLOCK, "recv: the rest of it is gone");

	/* a datagram to a port nobody holds: it is sent, and the socket's
	   next read finds nothing (a Windows host would fail that read with a
	   notice of its own, which the host side keeps from the game); a
	   datagram after it arrives as ever */
	unsigned short port_c = 0;
	check(port_test_free_udp_port(&port_c) == 0 && port_c != port_a && port_c != port_b, "a port nobody holds");
	test_socket_address to_nobody = test_ipv4(test_loopback, port_c);
	check(sendto(a, message, 6, 0, (const sockaddr *)&to_nobody, 0x10) == 6, "sendto a port nobody holds: sent");
	port_test_sleep(50);
	check(recvfrom(a, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 &&
		WSAGetLastError() == WSAEWOULDBLOCK, "the next read finds nothing, and fails no other way");
	check(sendto(b, message, 11, 0, (const sockaddr *)&to_a, 0x10) == 11 && wait_readable(a, 2000) &&
		recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 11, "and the next datagram arrives");

	check(sendto(b, message, 4, 1, (const sockaddr *)&to_a, 0x10) == -1 && other_reason(), "flags other than 0 are not taken");
	check(sendto(b, message, 4, 0, (const sockaddr *)&to_a, 8) == -1 && other_reason(), "a short address is not taken");
	check(closesocket(a) == 0 && closesocket(b) == 0, "closesocket");
	check(closesocket(a) == -1 && other_reason(), "closesocket on a closed socket fails");
	check(socket(AF_INET, SOCK_STREAM, IPPROTO_UDP) == -1 && other_reason(), "a kind the game never asks for");
	check(socket(-1, SOCK_DGRAM, IPPROTO_UDP) == -1 && other_reason(), "family NONE (transport_endpoint_open_for_type) fails");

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
	/* transport_endpoint_begin_connection 0xb51b0: non-blocking, then connect; 0 is made at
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

	/* the far end goes away: transport_endpoint_receive 0xb4fa0 reads 0, and writing
	   fails without stopping the program */
	s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	result = connect(s, (const sockaddr *)&to, 0x10);
	check(test_connection(s, 2000) == 1, "second connection made");
	far = port_test_accept(listener);
	port_test_close(far);
	check(wait_readable(s, 2000) && recv(s, buffer, sizeof(buffer), 0) == 0, "recv after the far end closed: 0");
	/* the far end's reset comes after the first send reaches it; a
	   select would not wait for it (the socket is readable from the end
	   of the stream on), so each try is a real pause apart: up to 2 s.
	   Under Wine with the sends back to back the reset came after the
	   last try in one run of four. */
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

	/* 8 keys (transport_start_network_libraries's count), not 9 */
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
	/* the machine itself connects; an address that is not a peer's secure
	   one does not, and is not "connected" to network_observer_answer_connect_request */
	IN_ADDR in;
	in.s_addr = htonl(test_loopback);
	check(XNetConnect(in) == 0 && XNetGetConnectStatus(in) == 2, "127.0.0.1 (the machine itself): connected");
	in.s_addr = htonl(0xc0000201UL);
	check(XNetConnect(in) != 0 && XNetGetConnectStatus(in) != 2, "a host address: not a peer's, not connected");
	in.s_addr = htonl(0x00010203UL);
	check(XNetConnect(in) != 0 && XNetGetConnectStatus(in) != 2, "an unknown secure address: not connected");
}

/* transport_start_network_libraries 0x8d840's start-up parameters */
static XNetStartupParams test_parameters(void)
{
	XNetStartupParams parameters;
	memset(&parameters, 0, sizeof(parameters));
	parameters.cfgSizeOfStruct = sizeof(parameters);
	parameters.cfgFlags = 0;
	parameters.cfgPrivatePoolSizeInPages = 12;
	parameters.cfgEnetReceiveQueueLength = 8;
	parameters.cfgIpFragMaxSimultaneous = 4;
	parameters.cfgIpFragMaxPacketDiv256 = 8;
	parameters.cfgSockMaxSockets = 24;
	parameters.cfgSockDefaultRecvBufsizeInK = 8;
	parameters.cfgSockDefaultSendBufsizeInK = 8;
	parameters.cfgKeyRegMax = 8;
	parameters.cfgSecRegMax = 40;
	parameters.cfgQosDataLimitDiv4 = 0xff;
	return parameters;
}

/* the console address the port gives a machine (online_native.cpp,
   port_own_address): its host address, the base in wPortOnline, and the
   two again as abEnet */
static XNADDR test_console_address(DWORD host, unsigned base)
{
	XNADDR address;
	BYTE *bytes = (BYTE *)&address;
	memset(&address, 0, sizeof(address));
	const BYTE parts[6] = { (BYTE)(host >> 24), (BYTE)(host >> 16), (BYTE)(host >> 8), (BYTE)host,
		(BYTE)(base >> 8), (BYTE)base };
	memcpy(bytes, parts, 4);
	memcpy(bytes + 8, parts + 4, 2);
	memcpy(bytes + 0xa, parts, 6);
	return address;
}

/* the game's byte swap (transport_title_address_update, transport_address_to_secure_xnet_ip) */
static DWORD byte_swap(DWORD v)
{
	return (((v & 0xff0000) | (v >> 16)) >> 8) | (((v << 16) | (v & 0xff00)) << 8);
}

/* transport_address_to_secure_xnet_ip 0x7aec0's test of a secure address, as the game holds it
   (byte-swapped): not 0 (transport_address_is_set), and its low byte, once swapped
   back, 0 */
static bool test_secure(IN_ADDR in)
{
	DWORD held = byte_swap(in.s_addr);
	return held != 0 && (BYTE)byte_swap(held) == 0;
}

static bool all_zero(const void *data, unsigned size)
{
	BYTE any = 0;
	for (unsigned i = 0; i < size; i++)
		any |= ((const BYTE *)data)[i];
	return any == 0;
}

static void startup(void)
{
	/* transport_start_network_libraries: link, then the three start-up calls, each 0 */
	XNetStartupParams parameters = test_parameters();
	check((XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0, "the link is up (PORT_ONLINE_ADDRESS set)");
	check(XNetStartup(&parameters) == 0, "XNetStartup with transport_start_network_libraries's parameters: 0");
	WSADATA data;
	memset(&data, 0xab, sizeof(data));
	check(WSAStartup(MAKEWORD(2, 0), &data) == 0 && data.port_unused00 == 0, "WSAStartup: 0, data cleared");
	DWORD online_parameters = 0;
	check(XOnlineStartup((XONLINE_STARTUP_PARAMS *)&online_parameters) == S_OK, "XOnlineStartup with a zeroed dword: 0");
	check(XOnlineGetLogonUsers() == NULL, "past its start-up the online service still answers offline");
}

/* the accounts and sign-in: PORT_ONLINE_ACCOUNTS, the account
   list as online_get_users 0x6c800 reads it, and a sign-in task as
   online_logon_add_user 0x6c8b0 starts it and online_logon_task_update 0x6c2a0 drives it */
static void accounts(void)
{
	port_test_setenv("PORT_ONLINE_ACCOUNTS", NULL);
	static XONLINE_USER users[16];     /* static: main's frame stays small */
	memset(users, 0xab, sizeof(users));
	DWORD count = 7;
	check(XOnlineGetUsers(users, &count) == S_OK && count == 0 && users[0].hr == (HRESULT)0xabababab,
		"accounts: none without the setting (S_OK, 0), nothing written");
	static XONLINE_USER four[XONLINE_MAX_LOGON_USERS];
	memset(four, 0, sizeof(four));
	XONLINETASK_HANDLE task = (XONLINETASK_HANDLE)-1;
	check(FAILED(XOnlineLogon(four, NULL, 0, NULL, &task)) && task == NULL, "sign-in with no accounts: a failure, no task");

	/* names that do not read whole are left out: a symbol, an empty one, 16 characters */
	port_test_setenv("PORT_ONLINE_ACCOUNTS", "Player One,bad*name,,Sixteen chars xx,P2");
	memset(users, 0xab, sizeof(users));
	check(XOnlineGetUsers(users, &count) == S_OK && count == 2, "accounts: the two names that read whole");
	check(strcmp(users[0].szGamertag, "Player One") == 0 && strcmp(users[1].szGamertag, "P2") == 0,
		"their gamertags at +0xc, in the setting's order");
	check(users[0].xuid.qwUserID != 0 && users[1].xuid.qwUserID != 0 && users[0].xuid.qwUserID != users[1].xuid.qwUserID,
		"each id is not 0 (xuid_valid) and is its own");
	check((users[0].xuid.dwUserFlags & 3) == 0 && (users[0].dwUserOptions & XONLINE_USER_OPTION_REQUIRE_PASSCODE) == 0 &&
		users[0].hr == S_OK && all_zero(users[0].passcode, sizeof(users[0].passcode)),
		"no guest number, no pass code, S_OK at +0x6c");
	check(users[2].hr == (HRESULT)0xabababab, "nothing written past the accounts");
	static XONLINE_USER again[16];
	DWORD count_again = 0;
	check(XOnlineGetUsers(again, &count_again) == S_OK && count_again == 2 && again[0].xuid.qwUserID == users[0].xuid.qwUserID,
		"an account keeps its id");

	/* a user the machine does not have */
	memcpy(&four[1], &users[0], sizeof(four[1]));
	four[1].xuid.qwUserID ^= 1;
	check(FAILED(XOnlineLogon(four, NULL, 0, NULL, &task)) && task == NULL, "sign-in with a user not on the machine: a failure, no task");

	/* an account at controller 1's place, the others cleared, as online_logon_add_user passes them */
	memset(four, 0, sizeof(four));
	memcpy(&four[1], &users[1], sizeof(four[1]));
	DWORD services[2] = { 6, 0x14 };
	check(XOnlineLogon(four, services, 2, NULL, &task) == S_OK && task != NULL, "sign-in with an account: S_OK and a task");
	check(XOnlineTaskContinue(task) == XONLINETASK_S_RUNNING && XOnlineLogonTaskGetResults(task) == XONLINETASK_S_RUNNING,
		"at first the task runs (status 0: the online task screen waits)");
	port_test_sleep(1100);
	check(XOnlineLogonTaskGetResults(task) == XONLINETASK_S_RUNNING, "the results do not end it");
	check(XOnlineTaskContinue(task) == XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE,
		"the first continue after the attempt's second ends it: no service");
	check(XOnlineLogonTaskGetResults(task) == XONLINE_E_LOGON_CANNOT_ACCESS_SERVICE,
		"the results then say the same (online_task_get_logon_status: status 4)");
	check(XOnlineGetLogonUsers() == NULL, "nobody is signed in");
	check(XOnlineTaskClose(task) == S_OK && FAILED(XOnlineTaskContinue(task)) && FAILED(XOnlineLogonTaskGetResults(task)),
		"closed (online_task_close): the task is gone");

	/* the tables' ends: 4 sign-in tasks and 16 accounts */
	XONLINETASK_HANDLE tasks[5];
	bool all = true;
	for (int i = 0; i < 4; i++)
		all = XOnlineLogon(four, services, 2, NULL, &tasks[i]) == S_OK && tasks[i] && all;
	check(all, "4 sign-ins at once");
	check(FAILED(XOnlineLogon(four, services, 2, NULL, &tasks[4])) && tasks[4] == NULL, "a 5th is refused, with no task");
	for (int i = 0; i < 4; i++)
		XOnlineTaskClose(tasks[i]);
	check(XOnlineLogon(four, services, 2, NULL, &task) == S_OK && XOnlineTaskClose(task) == S_OK, "closed, they leave room");
	port_test_setenv("PORT_ONLINE_ACCOUNTS", "a1,a2,a3,a4,a5,a6,a7,a8,a9,b1,b2,b3,b4,b5,b6,b7,b8");
	check(XOnlineGetUsers(users, &count) == S_OK && count == 16 && strcmp(users[15].szGamertag, "b7") == 0,
		"accounts: 16 of 17 names, all the game's list holds");
	port_test_setenv("PORT_ONLINE_ACCOUNTS", NULL);
	check(XOnlineGetUsers(users, &count) == S_OK && count == 0, "the setting removed: no accounts again");
}

static void addresses(void)
{
	/* transport_title_address_update 0x7a9b0 and transport_store_hardware_address 0x7ae70 */
	XNADDR own;
	memset(&own, 0xcc, sizeof(own));
	DWORD flags = XNetGetTitleXnAddr(&own);
	check(flags != XNET_GET_XNADDR_PENDING && flags != XNET_GET_XNADDR_NONE && (flags & 0x1c) != 0,
		"title address: there, with the bits transport_title_address_update tests");
	check(byte_swap(own.ina.s_addr) == test_loopback, "its host address is the one set, byte-swapped as the game keeps it");
	XNADDR expected = test_console_address(test_loopback, 0);
	check(memcmp(&own, &expected, sizeof(own)) == 0, "the rest: no online address, the base (0 here), abEnet from both");
	check(!all_zero(own.abEnet, sizeof(own.abEnet)), "abEnet, the machine's name to the game, is not zero");

	XNKID kid;
	XNKEY key;
	check(XNetCreateKey(&kid, &key) == 0, "a session's key");
	kid.ab[0] = (BYTE)((kid.ab[0] & 0xf) | XNET_XNKID_SYSTEM_LINK);
	check(XNetRegisterKey(&kid, &key) == 0, "registered");

	/* transport_security_get_address 0x7adf0 */
	IN_ADDR in;
	check(XNetXnAddrToInAddr(&own, &kid, &in) == 0 && byte_swap(in.s_addr) == 0x7f000001UL,
		"the machine's own console address: 127.0.0.1 (network_session_join joins nothing there)");
	XNKID stranger;
	memset(&stranger, 0x77, sizeof(stranger));
	in.s_addr = 0xffffffffUL;
	check(XNetXnAddrToInAddr(&own, &stranger, &in) != 0 && in.s_addr == 0, "a key not registered: fails, clears");
	XNADDR peer = test_console_address(0x0a000002UL, 1234);
	check(XNetXnAddrToInAddr(&peer, &kid, &in) == 0 && test_secure(in), "a peer: a secure address transport_address_to_secure_xnet_ip takes");
	IN_ADDR again;
	check(XNetXnAddrToInAddr(&peer, &kid, &again) == 0 && again.s_addr == in.s_addr, "the same peer: the same address");
	XNADDR none;
	memset(&none, 0, sizeof(none));
	check(XNetXnAddrToInAddr(&none, &kid, &again) != 0 && again.s_addr == 0, "no host address: fails, clears");

	/* transport_security_resolve_address 0x7ab60 */
	XNADDR back;
	XNKID back_kid;
	check(XNetInAddrToXnAddr(in, &back, &back_kid) == 0 && memcmp(&back, &peer, sizeof(peer)) == 0 &&
		memcmp(&back_kid, &kid, sizeof(kid)) == 0, "back: the peer's console address, whole, and the key");
	check(XNetConnect(in) == 0 && XNetGetConnectStatus(in) == 2, "a peer's secure address: connected at once");
	IN_ADDR unknown;
	unknown.s_addr = htonl(0x007f7f7fUL);
	memset(&back, 0xff, sizeof(back));
	memset(&back_kid, 0xff, sizeof(back_kid));
	check(XNetInAddrToXnAddr(unknown, &back, &back_kid) != 0 && all_zero(&back, sizeof(back)) &&
		all_zero(&back_kid, sizeof(back_kid)), "an unknown secure address: fails, clears");
	IN_ADDR loopback;
	loopback.s_addr = htonl(test_loopback);
	check(XNetInAddrToXnAddr(loopback, &back, &back_kid) != 0, "127.0.0.1 is not a secure address (transport_address_to_secure_xnet_ip never asks)");

	/* a datagram to an unknown secure address has no route (transport_endpoint_send_to) */
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address to_unknown = test_ipv4(byte_swap(unknown.s_addr), 1000);
	check(sendto(s, "x", 1, 0, (const sockaddr *)&to_unknown, 0x10) == -1 && WSAGetLastError() == WSAEHOSTUNREACH,
		"sendto an unknown secure address: WSAEHOSTUNREACH");
	closesocket(s);

	/* 40 peers (cfgSecRegMax), not 41 */
	int made = 1;
	for (int i = 0; i < 64; i++)
	{
		XNADDR other = test_console_address(0x0a010000UL + (DWORD)i, 1234);
		IN_ADDR result;
		if (XNetXnAddrToInAddr(&other, &kid, &result) == 0)
			made++;
	}
	check(made == 40, "40 peers (transport_start_network_libraries's cfgSecRegMax), not 41");

	/* releasing the key drops its peers */
	check(XNetUnregisterKey(&kid) == 0, "the key released");
	check(XNetInAddrToXnAddr(in, &back, &back_kid) != 0 && XNetGetConnectStatus(in) != 2 && XNetConnect(in) != 0,
		"its peers go with it");
	check(XNetRegisterKey(&kid, &key) == 0 && XNetCleanup() == 0 && XNetUnregisterKey(&kid) != 0,
		"XNetCleanup drops every key");
	XNetStartupParams parameters = test_parameters();
	XNetStartup(&parameters);
}

/* qos_target_status 0x7b720: 0 nothing sent, 1 probing, 2 partial,
   3 complete (or unknown), 4 disabled, 5 contacted */
static long qos_status(const XNQOS *qos, long index)
{
	const XNQOSINFO *info = &qos->axnqosinfo[index];
	if (info->bFlags & XNET_XNQOSINFO_COMPLETE)
	{
		if (info->bFlags & XNET_XNQOSINFO_TARGET_DISABLED)
			return 4;
		return (info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) ? 5 : 3;
	}
	if (info->bFlags & XNET_XNQOSINFO_PARTIAL_COMPLETE)
		return 2;
	return info->cProbesXmit > 0;
}

/* polls the link once a frame (as transport_update does) until nothing is
   pending (qos_is_complete 0x7b6c0) or the time is up */
static bool qos_wait(const XNQOS *qos, int milliseconds)
{
	for (int waited = 0; qos && waited <= milliseconds; waited += 10)
	{
		XNetGetEthernetLinkStatus();
		if (qos->cxnqosPending == 0)
			return true;
		port_test_sleep(10);
	}
	return false;
}

static const char test_description[] = "a session's description";

static void set_base(unsigned base);

static void qos(void)
{
	/* the QoS port is the game's 1002 plus the base, so not base 0 */
	unsigned base = 0;
	check(port_test_free_base(&base) == 0, "QoS: a base with game ports 1000 and 1002 free");
	/* The last start had port 1002 itself where a program may take it (as
	   root, or in the emulator), and a second start keeps that socket even
	   when the base changes. */
	XNetCleanup();
	set_base(base);
	XNKID kid, stranger;
	XNKEY key;
	check(XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0, "QoS: a session's key");
	memset(&stranger, 0x5a, sizeof(stranger));
	XNADDR own;
	XNetGetTitleXnAddr(&own);

	/* network_session_set_key 0x5fb00, then session_listing_update_probe_reply 0x731d0 */
	check(XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0, "listen under the key (1)");
	check(XNetQosListen(&kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0, "the data to answer with (5)");
	check(XNetQosListen(&kid, NULL, 0, 20000, 9) == 0, "the rate (9)");
	static BYTE big[0x3fd];
	check(XNetQosListen(&kid, big, 0x3fc, 0, 5) == 0 && XNetQosListen(&kid, big, sizeof(big), 0, 5) != 0,
		"0x3fc bytes of data (cfgQosDataLimitDiv4 0xff), not 0x3fd");
	check(XNetQosListen(&kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0, "the data again");
	check(XNetQosListen(&stranger, big, sizeof(big), 0, 5) != 0, "a new listener refuses too much data");
	check(XNetQosListen(&stranger, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) != 0, "no listener to stop for a key not listened under");

	/* network_observer_channel_probe 0x77480: 8 probes, 16384 bits a
	   second (qos_lookup's rate for NONE); one target answers, one (a key
	   not listened under) does not and completes when its time is up */
	const XNADDR *addresses[2] = { &own, &own };
	const XNKID *kids[2] = { &kid, &stranger };
	const XNKEY *keys[2] = { &key, &key };
	XNQOS *probe = NULL;
	unsigned asked = port_net_milliseconds();
	check(XNetQosLookup(2, addresses, kids, keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && probe &&
		probe->cxnqos == 2 && probe->axnqosinfo[0].cProbesXmit == 1, "a lookup of two targets: 0, a result, one probe out");
	check(qos_wait(probe, 4000), "it completes (qos_is_complete), the unanswered target too");
	asked = port_net_milliseconds() - asked;
	check(asked >= 1900 && asked < 3000, "after 2 seconds");
	if (probe && probe->cxnqosPending == 0)
	{
		const XNQOSINFO *info = &probe->axnqosinfo[0];
		check(qos_status(probe, 0) == 5 && qos_status(probe, 1) == 3, "contacted (5); the other complete, not contacted (3)");
		check(info->cProbesXmit == 8 && info->cProbesRecv == 8, "8 probes sent, 8 answered");
		check((info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED) && info->cbData == sizeof(test_description) &&
			info->pbData && memcmp(info->pbData, test_description, sizeof(test_description)) == 0,
			"the listener's data (qos_target_result)");
		check(info->wRttMinInMsecs <= info->wRttMedInMsecs && info->wRttMedInMsecs < 2000, "round trips: minimum, median");
		check(info->dwUpBitsPerSec == 16384 && info->dwDnBitsPerSec == 20000, "rates: the lookup's up, the listener's down");
		check(probe->axnqosinfo[1].cProbesRecv == 0 && !(probe->axnqosinfo[1].bFlags & XNET_XNQOSINFO_DATA_RECEIVED),
			"nothing from the other");
	}

	/* session_state_joining_update_lookup 0x6f4b0: no probes, only the data */
	XNQOS *data_only = NULL;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 0, 4096, 0, 0, &data_only) == 0 && qos_wait(data_only, 3000) &&
		qos_status(data_only, 0) == 5 && data_only->axnqosinfo[0].cbData == sizeof(test_description),
		"a lookup with no probes: the data");

	/* network_session_release_key 0x5fb60 */
	check(XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0, "listening stops (0x10)");
	check(XNetQosRelease(probe) == 0 && XNetQosRelease(data_only) == 0, "XNetQosRelease: 0 (qos_release forgets them)");
	check(XNetQosRelease(probe) != 0, "a result released twice: 1");

	/* the online service's probe (qos_service_lookup 0x7b5e0, which
	   online_logon_update_qos_probe 0x2bb04e starts while a sign-in task's status is 1):
	   no service, so a result complete at once, its one target not
	   contacted; the game counts it as done, takes no measurement from it
	   and releases it (online_logon_finish_qos_probe 0x2bb0e9), so it does not start a
	   new probe the next frame */
	XNQOS *service = NULL, *service_again = NULL;
	check(XNetQosServiceLookup(0, 0, &service) == 0 && service && service->cxnqos == 1 && service->cxnqosPending == 0,
		"the service's probe: 0, a result with nothing pending (qos_is_complete)");
	check(service && qos_status(service, 0) == 3 && !(service->axnqosinfo[0].bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) &&
		service->axnqosinfo[0].cProbesXmit == 0 && service->axnqosinfo[0].cbData == 0,
		"its target complete, not contacted (3): no measurement (qos_target_result)");
	check(XNetQosServiceLookup(0, 0, &service_again) == 0 && service_again && service_again != service,
		"a second call: a result of its own");
	check(XNetQosRelease(service) == 0 && XNetQosRelease(service_again) == 0 && XNetQosRelease(service) != 0,
		"both released, each once");

	/* the tables' ends: 8 listeners, one a key; 32 lookups at once, the
	   game's own pool of handles (qos_attempts_initialize 0x7b3e0); 64 targets a
	   lookup. One past each is refused, and room given back is used again */
	XNKID listened[9];
	bool all = true;
	for (int i = 0; i < 9; i++)
	{
		memset(&listened[i], 0x60 + i, sizeof(listened[i]));
		if (i < 8)
			all = all && XNetQosListen(&listened[i], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0;
	}
	check(all, "8 listeners");
	check(XNetQosListen(&listened[8], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) != 0, "a 9th is refused");
	check(XNetQosListen(&listened[3], NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0 &&
		XNetQosListen(&listened[8], NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0, "one stopped, and the 9th listens");
	all = true;
	for (int i = 0; i < 9; i++)
		all = (XNetQosListen(&listened[i], NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0) == (i != 3) && all;
	check(all, "every listener stopped");
	static XNQOS *lookups[33];
	const XNKID *nobody[1] = { &stranger };
	all = true;
	for (int i = 0; i < 32; i++)
		all = XNetQosLookup(1, addresses, nobody, keys, 0, 0, 0, 1, 16384, 0, 0, &lookups[i]) == 0 && lookups[i] && all;
	check(all, "32 lookups at once");
	check(XNetQosLookup(1, addresses, nobody, keys, 0, 0, 0, 1, 16384, 0, 0, &lookups[32]) != 0 && !lookups[32],
		"a 33rd is refused, with no result");
	check(XNetQosRelease(lookups[5]) == 0 &&
		XNetQosLookup(1, addresses, nobody, keys, 0, 0, 0, 1, 16384, 0, 0, &lookups[5]) == 0, "one released, and the next has room");
	all = true;
	for (int i = 0; i < 32; i++)
		all = XNetQosRelease(lookups[i]) == 0 && all;
	check(all, "every lookup released");
	static const XNADDR *many_addresses[65];
	static const XNKID *many_kids[65];
	static const XNKEY *many_keys[65];
	for (int i = 0; i < 65; i++)
	{
		many_addresses[i] = &own;
		many_kids[i] = &stranger;
		many_keys[i] = &key;
	}
	XNQOS *many = NULL;
	check(XNetQosLookup(65, many_addresses, many_kids, many_keys, 0, 0, 0, 1, 16384, 0, 0, &many) != 0 && !many,
		"65 targets in a lookup are refused");
	check(XNetQosLookup(64, many_addresses, many_kids, many_keys, 0, 0, 0, 20, 16384, 0, 0, &many) == 0 && many &&
		many->cxnqos == 64 && qos_wait(many, 4000) && many->axnqosinfo[63].cProbesXmit == 16,
		"64 are not; of 20 probes to each, 16 are sent");
	check(XNetQosRelease(many) == 0, "and the lookup is released");

	/* clean-up completes what is pending */
	XNQOS *pending = NULL;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 8, 16384, 0, 0, &pending) == 0 && pending &&
		pending->cxnqosPending == 1, "a lookup nobody answers now");
	check(XNetCleanup() == 0 && pending && pending->cxnqosPending == 0 && qos_status(pending, 0) == 3,
		"XNetCleanup completes it, not contacted");
	check(XNetQosRelease(pending) == 0, "and it is released after");
	set_base(0);
}

/* waits for a datagram on s and reads it (the port drops one that is not
   its own and goes on); its size, or -1 */
static int receive_one(long s, char *buffer, int size, test_socket_address *from)
{
	for (int waited = 0; waited < 5000; waited += 20)
	{
		XNetGetEthernetLinkStatus();           /* transport_update polls it every frame */
		if (!wait_readable(s, 20))
			continue;
		int from_length = sizeof(*from);
		int read = recvfrom(s, buffer, size, 0, (sockaddr *)from, &from_length);
		if (read >= 0)
			return from_length == 0x10 ? read : -1;
		if (WSAGetLastError() != WSAEWOULDBLOCK)
			return -1;
	}
	return -1;
}

static void set_base(unsigned base)
{
	char text[16];
	sprintf(text, "%u", base);
	port_test_setenv("PORT_ONLINE_PORT_BASE", text);
	XNetStartupParams parameters = test_parameters();
	XNetStartup(&parameters);
}

/* what the client's process needs of the host's: all a host that splits a
   process in two has to hand over is already there, and a host that
   starts the program again hands this over (online_native_test_host.c) */
struct test_second
{
	XNADDR host;
	XNKID kid;
	XNKEY key;
	unsigned base;
};

/* the client: joins the host's session as network_session_join 0x59e50 does,
   once under a key the host never registered (dropped there), then
   under the session's; and reads the host's answer */
static void client(const XNADDR *host, const XNKID *kid, const XNKEY *key, unsigned base)
{
	failures = 0;
	who = "(client) ";
	XNetCleanup();
	set_base(base);
	XNADDR own;
	check(XNetGetTitleXnAddr(&own) != XNET_GET_XNADDR_NONE && memcmp(&own, host, sizeof(own)) != 0,
		"a console address of its own");
	XNKID other;
	XNKEY other_key;
	check(XNetCreateKey(&other, &other_key) == 0 && XNetRegisterKey(&other, &other_key) == 0 &&
		XNetRegisterKey(kid, key) == 0, "the session's key, and another the host lacks");
	long c = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any = test_ipv4(0, 1000);
	check(c != -1 && bind(c, (const sockaddr *)&any, 0x10) == 0, "port 1000 on any address");
	IN_ADDR to_host, again;
	check(XNetXnAddrToInAddr(host, &other, &to_host) == 0 && test_secure(to_host), "the host's secure address");
	test_socket_address to = test_ipv4(byte_swap(to_host.s_addr), 1000);
	check(sendto(c, "lost", 4, 0, (const sockaddr *)&to, 0x10) == 4, "a datagram under the other key");
	check(XNetXnAddrToInAddr(host, kid, &again) == 0 && again.s_addr == to_host.s_addr, "the same address, now under the session's key");
	char join[4 + 16] = { 'j', 'o', 'i', 'n' };
	check(XNetRandom((BYTE *)join + 4, 16) == 0 && sendto(c, join, sizeof(join), 0, (const sockaddr *)&to, 0x10) == (int)sizeof(join),
		"the join, with 16 random bytes");
	char buffer[32];
	test_socket_address from;
	memset(buffer, 0, sizeof(buffer));
	int read = receive_one(c, buffer, sizeof(buffer), &from);
	check(read == 7 && memcmp(buffer, "welcome", 7) == 0, "the host's answer");
	check(from.family == AF_INET && from.ipv4_address == to_host.s_addr && from.port == htons(1000),
		"from the host's secure address and port 1000");

	/* network_observer_channel_probe: the host, under the session's key */
	const XNADDR *addresses[1] = { host };
	const XNKID *kids[1] = { kid };
	const XNKEY *keys[1] = { key };
	XNQOS *probe = NULL;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && qos_wait(probe, 4000),
		"a QoS lookup of the host completes");
	check(probe && qos_status(probe, 0) == 5 && probe->axnqosinfo[0].cProbesRecv == 8, "the host answers all 8 probes");
	check(probe && probe->axnqosinfo[0].cbData == sizeof(test_description) && probe->axnqosinfo[0].pbData &&
		memcmp(probe->axnqosinfo[0].pbData, test_description, sizeof(test_description)) == 0, "with its session's data");
	check(XNetQosRelease(probe) == 0, "released");
	closesocket(c);
	port_test_exit(failures ? 1 : 0);
}

static void peers(void)
{
	/* each process's game ports 1000 and 1002 land on free host ports */
	unsigned host_base = 0, client_base = 0;
	check(port_test_free_base(&host_base) == 0 && port_test_free_base(&client_base) == 0 &&
		host_base != client_base && (host_base > client_base ? host_base - client_base : client_base - host_base) > 2,
		"two bases with free ports");
	unsigned short host_port = (unsigned short)(host_base + 1000u);
	/* Release the preceding check's port before starting the host. */
	XNetCleanup();
	set_base(host_base);
	XNADDR host;
	XNetGetTitleXnAddr(&host);
	XNKID kid;
	XNKEY key;
	check(XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0, "the host's session key");
	check(XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		XNetQosListen(&kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0,
		"the host listens for QoS probes, with its session's data");
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any = test_ipv4(0, 1000);
	check(s != -1 && bind(s, (const sockaddr *)&any, 0x10) == 0, "the host's port 1000");

	/* a port another socket holds: the bind fails with the host's own
	   reason, which transport_endpoint_open_at_local_address 0xb4ed0 reads and drops, and the port
	   prints one error line for it */
	long taken = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	unsigned long reports = port_net_bind_reports();
	int reason = 0;
	check(taken != -1 && bind(taken, (const sockaddr *)&any, 0x10) == -1 && (reason = WSAGetLastError()) != 0 &&
		reason != WSAEWOULDBLOCK && reason != WSAEHOSTUNREACH, "port 1000 again: the bind fails, with the host's reason");
	check(port_net_bind_reports() == reports + 1, "and one error line is printed for it");
	check(bind(taken, (const sockaddr *)&any, 0x10) == -1 && port_net_bind_reports() == reports + 1, "and none when it fails again");
	closesocket(taken);

	/* while a port is taken the link reads as down, so that the game tells
	   its player, after one look that says up (the game stops only what it
	   has seen up); and up again once the port is free */
	taken = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	long again = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address last = test_ipv4(0, 1006);
	check(bind(taken, (const sockaddr *)&last, 0x10) == 0 && bind(again, (const sockaddr *)&last, 0x10) == -1,
		"port 1006 twice: the second bind fails");
	bool seen_up = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0, stayed_down = true;
	for (int i = 0; i < 12; i++)
	{
		stayed_down = stayed_down && XNetGetEthernetLinkStatus() == 0;
		port_test_sleep(100);
	}
	check(seen_up && stayed_down, "the link is up for one look, then down while the port is taken");
	check(port_net_bind_reports() == reports + 1, "another port of the same set, refused for the same reason, is no new line");
	closesocket(taken);
	bool up_again = false;
	for (int i = 0; i < 20 && !up_again; i++)
	{
		port_test_sleep(100);
		up_again = XNetGetEthernetLinkStatus() == XNET_ETHERNET_LINK_ACTIVE;
	}
	check(up_again && bind(again, (const sockaddr *)&last, 0x10) == 0, "and up once it is free, for the game to take");
	closesocket(again);

	/* a datagram without the port's header is not the port's */
	char buffer[32];
	check(port_test_send_raw(host_port, "stray", 5) == 0, "a datagram that is not the port's");
	int from_length = 0x10;
	test_socket_address from;
	bool dropped = wait_readable(s, 2000);
	dropped = dropped && recvfrom(s, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 &&
		WSAGetLastError() == WSAEWOULDBLOCK;
	check(dropped, "it is dropped: WSAEWOULDBLOCK");

	/* some drawn before there are two processes, as in a program that ran
	   for a while */
	BYTE random[16];
	check(XNetRandom(random, sizeof(random)) == 0 && !all_zero(random, sizeof(random)), "16 random bytes");

	test_second second;
	memset(&second, 0, sizeof(second));
	second.host = host;
	second.kid = kid;
	second.key = key;
	second.base = client_base;
	int child = port_test_second(&second, sizeof(second));
	if (child == 0)
	{
		closesocket(s);
		client(&host, &kid, &key, client_base);
	}
	check(child > 0, "the client's process");
	memset(buffer, 0, sizeof(buffer));
	int read = receive_one(s, buffer, sizeof(buffer), &from);
	check(read == 20 && memcmp(buffer, "join", 4) == 0, "the join (the datagram under a key not registered here was dropped)");
	check(XNetRandom(random, sizeof(random)) == 0 && memcmp(buffer + 4, random, sizeof(random)) != 0,
		"the two copies' next random bytes differ (session identifiers are made from them)");
	IN_ADDR in;
	in.s_addr = from.ipv4_address;
	check(from.family == AF_INET && test_secure(in) && from.port == htons(1000),
		"from a secure address, and the client's own game port 1000");

	/* transport_security_resolve_address */
	XNADDR remote;
	XNKID remote_kid;
	XNADDR expected = test_console_address(test_loopback, client_base);
	check(XNetInAddrToXnAddr(in, &remote, &remote_kid) == 0, "transport_security_resolve_address: the address goes back");
	check(memcmp(&remote, &expected, sizeof(remote)) == 0, "to the client's console address, whole (as its channel holds it)");
	check(memcmp(&remote_kid, &kid, sizeof(kid)) == 0, "and the session's key (in the game's registry)");
	check(XNetGetConnectStatus(in) == 2 && XNetConnect(in) == 0, "connected: network_observer_answer_connect_request lets the request through");
	check(sendto(s, "welcome", 7, 0, (const sockaddr *)&from, 0x10) == 7, "the answer, to the client's secure address");
	/* the host goes on with its frames (answering the client's probes)
	   until the client is done */
	int status = -1;
	if (child > 0)
	{
		status = -2;
		for (int waited = 0; status == -2 && waited < 15000; waited += 10)
		{
			XNetGetEthernetLinkStatus();
			status = port_test_wait_child(child, 10);
		}
		if (status == -2)
			status = port_test_wait_child(child, -1);
	}
	check(status == 0, "every check in the client passes");
	XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
	closesocket(s);
	XNetUnregisterKey(&kid);
	set_base(0);
}

/* ---- what a stranger on the network can send ---- */

/* a datagram as another copy (or a program that pretends to be one) sends
   it: the port's header, then the body; from a loopback host address, so
   many times */
static bool send_forged(DWORD source, unsigned port, int kind, const XNADDR *sender, const XNKID *kid,
	const void *body, int length, int times = 1)
{
	BYTE whole[sizeof(port_net_frame) + 64];
	port_net_frame frame;
	memset(&frame, 0, sizeof(frame));
	memcpy(frame.magic, PORT_NET_MAGIC, 4);
	frame.kind = (unsigned char)kind;
	memcpy(frame.sender, sender, sizeof(frame.sender));
	memcpy(frame.kid, kid, sizeof(frame.kid));
	memcpy(whole, &frame, sizeof(frame));
	for (int i = 0; i < length; i++)
		whole[sizeof(frame) + i] = ((const BYTE *)body)[i];
	return port_test_send_from(source, (unsigned short)port, whole, (int)sizeof(frame) + length, times) == 0;
}

/* A copy that leaves a session: it releases the key (network_session_close
   0x5a520), and a frame later its observer closes the connection and
   sends the peer word of it (0x784a0), which has to go out although the
   peer went with the key; the peer's port is read by the test itself */
static void last_word(void)
{
	unsigned base = 0, far_base = 0;
	check(port_test_free_base(&base) == 0 && port_test_free_base(&far_base) == 0 && base != far_base, "last word: two bases");
	set_base(far_base);
	long far = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address any = test_ipv4(0, 1001);
	check(far != -1 && bind(far, (const sockaddr *)&any, 0x10) == 0, "last word: the peer's port");
	set_base(base);
	const XNADDR peer = test_console_address(test_loopback, far_base);
	XNKID kid;
	XNKEY key;
	IN_ADDR in;
	check(XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0 && XNetXnAddrToInAddr(&peer, &kid, &in) == 0,
		"last word: a session with a peer");
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address to = test_ipv4(byte_swap(in.s_addr), 1001);
	check(XNetUnregisterKey(&kid) == 0 && XNetGetConnectStatus(in) != 2, "last word: the key released, the peer not connected");
	port_net_frame frame;
	port_net_address from;
	char buffer[64];
	check(sendto(s, "closed", 6, 0, (const sockaddr *)&to, 0x10) == 6 && wait_readable(far, 2000) &&
		port_net_receive_frame((int)far, &frame, buffer, sizeof(buffer), &from) == 6 && memcmp(buffer, "closed", 6) == 0 &&
		frame.kind == PORT_NET_FRAME_SECURE && memcmp(frame.kid, &kid, sizeof(kid)) == 0,
		"last word: it reaches the peer, under the session's key");
	IN_ADDR again;
	check(XNetRegisterKey(&kid, &key) == 0 && XNetXnAddrToInAddr(&peer, &kid, &again) == 0 && again.s_addr != in.s_addr &&
		XNetGetConnectStatus(in) != 2, "last word: joined again, the peer is a new one and the old address stays gone");
	port_test_sleep(2100);
	check(sendto(s, "closed", 6, 0, (const sockaddr *)&to, 0x10) == -1 && WSAGetLastError() == WSAEHOSTUNREACH,
		"last word: 2 seconds later the old address has no route (WSAEHOSTUNREACH)");
	XNetUnregisterKey(&kid);
	closesocket(s);
	closesocket(far);
	set_base(0);
}

/* the next datagram the game gets on s, read as it reads: its size and,
   of a secure one, the sender's secure address; -1 when there is none
   (a datagram sent on the loopback network is there when it is sent) */
static int read_now(long s, char *buffer, int size, IN_ADDR *from)
{
	test_socket_address address;
	int length = sizeof(address);
	memset(buffer, 0, (unsigned)size);
	int read = recvfrom(s, buffer, size, 0, (sockaddr *)&address, &length);
	from->s_addr = read >= 0 ? address.ipv4_address : 0;
	return read;
}

/* whatever still waits on s, read and forgotten, so one check's datagrams
   are not the next one's; frame by frame, with the link polled in each
   (transport_update), since a slow host may not read all of it in one */
static void read_out(long s)
{
	char buffer[64];
	IN_ADDR from;
	int read;
	do
	{
		XNetGetEthernetLinkStatus();
		read = 0;
		while (read_now(s, buffer, sizeof(buffer), &from) >= 0)
			read++;
	}
	while (read);
}

/* whether a secure address still stands for this console address and key */
static bool still_peer(IN_ADDR in, const XNADDR *address, const XNKID *kid)
{
	XNADDR back;
	XNKID back_kid;
	return XNetInAddrToXnAddr(in, &back, &back_kid) == 0 && memcmp(&back, address, sizeof(back)) == 0 &&
		memcmp(&back_kid, kid, sizeof(back_kid)) == 0;
}

static void outsiders(void)
{
	static const DWORD here = 0x7f000001UL, elsewhere = 0x7f000002UL, third = 0x7f000003UL;
	unsigned base = 0, far_base = 0;
	check(port_test_free_base(&base) == 0 && port_test_free_base(&far_base) == 0 && base != far_base,
		"outsiders: two bases with free ports");

	/* a machine whose QoS port the test itself reads (below) */
	set_base(far_base);
	long far_probes = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any_probes = test_ipv4(0, 1002);
	check(far_probes != -1 && bind(far_probes, (const sockaddr *)&any_probes, 0x10) == 0, "outsiders: another machine's QoS port");

	/* the QoS port is opened once, so an earlier check's is closed first */
	XNetCleanup();
	set_base(base);
	unsigned port = base + 1000u, probe_port = base + 1002u;
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any = test_ipv4(0, 1000);
	check(s != -1 && bind(s, (const sockaddr *)&any, 0x10) == 0, "outsiders: port 1000");
	XNKID kid, second_kid;
	XNKEY key, second_key;
	check(XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0 && XNetCreateKey(&second_kid, &second_key) == 0 &&
		XNetRegisterKey(&second_kid, &second_key) == 0, "outsiders: two sessions' keys");
	XNADDR own;
	XNetGetTitleXnAddr(&own);
	char buffer[64];
	IN_ADDR from, again;

	/* a header with nothing after it ends no look at the socket */
	const XNADDR member = test_console_address(here, 60001);
	IN_ADDR member_in;
	check(XNetXnAddrToInAddr(&member, &kid, &member_in) == 0, "outsiders: a member the game knows");
	send_forged(here, port, PORT_NET_FRAME_SECURE, &member, &kid, NULL, 0);
	send_forged(here, port, PORT_NET_FRAME_PLAIN, &member, &kid, NULL, 0);
	send_forged(here, port, PORT_NET_FRAME_SECURE, &member, &kid, "real", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == 4 && memcmp(buffer, "real", 4) == 0 && from.s_addr == member_in.s_addr,
		"outsiders: datagrams with nothing in them are passed over, the next one read");
	read_out(s);

	/* another machine cannot speak for a member that is there */
	send_forged(elsewhere, port, PORT_NET_FRAME_SECURE, &member, &kid, "fake", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == -1 && WSAGetLastError() == WSAEWOULDBLOCK,
		"outsiders: a member's name on a datagram from another machine: dropped");
	send_forged(here, port, PORT_NET_FRAME_SECURE, &member, &kid, "mine", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == 4 && memcmp(buffer, "mine", 4) == 0, "outsiders: the member's own still come");
	read_out(s);
	/* a member whose datagrams leave by its machine's other address */
	const XNADDR two_homes = test_console_address(0x0a090807UL, 60002);
	send_forged(elsewhere, port, PORT_NET_FRAME_SECURE, &two_homes, &kid, "one", 3);
	int first = read_now(s, buffer, sizeof(buffer), &from);
	send_forged(elsewhere, port, PORT_NET_FRAME_SECURE, &two_homes, &kid, "two", 3);
	int next = read_now(s, buffer, sizeof(buffer), &again);
	check(first == 3 && next == 3 && test_secure(from) && again.s_addr == from.s_addr,
		"outsiders: a machine with two addresses is heard from the one it sends from");
	send_forged(third, port, PORT_NET_FRAME_SECURE, &two_homes, &kid, "fake", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == -1, "outsiders: and from no other");
	read_out(s);

	/* senders that are no other machine */
	const XNADDR everyone = test_console_address(0xffffffffUL, 60003), group = test_console_address(0xe0000001UL, 60003),
		nobody = test_console_address(0x00000102UL, 60003);
	send_forged(here, port, PORT_NET_FRAME_SECURE, &own, &kid, "self", 4);
	send_forged(here, port, PORT_NET_FRAME_SECURE, &everyone, &kid, "all", 3);
	send_forged(here, port, PORT_NET_FRAME_SECURE, &group, &kid, "group", 5);
	send_forged(here, port, PORT_NET_FRAME_SECURE, &nobody, &kid, "none", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == -1, "outsiders: this machine, a group, everyone or nobody as the sender: dropped");
	check(XNetXnAddrToInAddr(&everyone, &kid, &again) != 0 && again.s_addr == 0 && XNetXnAddrToInAddr(&group, &kid, &again) != 0 &&
		XNetXnAddrToInAddr(&nobody, &kid, &again) != 0, "outsiders: and such an address is no peer's");
	read_out(s);

	/* a datagram under another key does not take the member with it */
	send_forged(here, port, PORT_NET_FRAME_SECURE, &member, &second_kid, "next", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == 4 && from.s_addr == member_in.s_addr && still_peer(member_in, &member, &second_kid),
		"outsiders: the member under the second key: the same secure address");
	check(XNetUnregisterKey(&second_kid) == 0 && still_peer(member_in, &member, &kid) && XNetGetConnectStatus(member_in) == 2,
		"outsiders: that key released, the member goes on under the first");
	read_out(s);

	/* made-up senders do not fill the peers' room */
	for (int i = 0; i < 100; i++)
	{
		const XNADDR made_up = test_console_address(0x0a020000UL + (DWORD)i, 60004);
		send_forged(here, port, PORT_NET_FRAME_SECURE, &made_up, &kid, "crowd", 5);
		XNetGetEthernetLinkStatus();       /* a frame for each */
		read_now(s, buffer, sizeof(buffer), &from);
	}
	read_out(s);
	const XNADDR late = test_console_address(here, 60005), invited = test_console_address(0x0a030001UL, 60005);
	send_forged(here, port, PORT_NET_FRAME_SECURE, &late, &kid, "late", 4);
	check(read_now(s, buffer, sizeof(buffer), &from) == 4 && still_peer(from, &late, &kid),
		"outsiders: after 100 made-up senders a new machine is still heard");
	check(XNetXnAddrToInAddr(&invited, &kid, &again) == 0 && test_secure(again), "outsiders: and one the game looks up has room");
	check(still_peer(member_in, &member, &kid), "outsiders: the member the game knows kept its place");

	/* the most read at once: with more there always, the game's loop
	   (network_link_receive, until nothing comes) ends; then it reads on */
	port_test_sleep(300);                  /* the reads up to here are made up for */
	int taken = 0;
	bool held = false;
	while (taken < 40000 && !held)
	{
		send_forged(here, port, PORT_NET_FRAME_SECURE, &member, &kid, "flood", 5, 100);
		for (int i = 0; i < 100 && !held; i++)
		{
			held = read_now(s, buffer, sizeof(buffer), &from) < 0;
			taken += !held;
		}
	}
	check(held && WSAGetLastError() == WSAEWOULDBLOCK && taken >= 32,
		"outsiders: a flood does not hold the game's read loop (WSAEWOULDBLOCK while more is there)");
	XNetGetEthernetLinkStatus();           /* the next frame (transport_update) */
	check(read_now(s, buffer, sizeof(buffer), &from) == 5, "outsiders: and the reading goes on a frame later");
	port_test_sleep(300);
	read_out(s);

	/* answers to a probe count only from a machine that was asked, under
	   the key it was asked under */
	const XNADDR far_machine = test_console_address(here, far_base);
	const XNADDR *addresses[1] = { &far_machine };
	const XNKID *kids[1] = { &kid };
	const XNKEY *keys[1] = { &key };
	XNQOS *probe = NULL;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 2, 16384, 0, 0, &probe) == 0 && probe && probe->cxnqosPending == 1,
		"outsiders: a lookup of the other machine");
	for (DWORD id = 1; id <= 200; id++)
	{
		BYTE answer[14 + 4] = { (BYTE)id, (BYTE)(id >> 8), 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 4, 0, 'f', 'a', 'k', 'e' };
		send_forged(elsewhere, probe_port, PORT_NET_FRAME_QOS_REPLY, &far_machine, &kid, answer, sizeof(answer));
		if (id % 50 == 0)
			XNetGetEthernetLinkStatus();
	}
	check(probe && probe->axnqosinfo[0].cProbesRecv == 0 && !(probe->axnqosinfo[0].bFlags & XNET_XNQOSINFO_DATA_RECEIVED),
		"outsiders: answers with guessed numbers are not taken");
	port_net_frame asked;
	port_net_address asker;
	BYTE question[64];
	memset(question, 0, sizeof(question));
	int size = wait_readable(far_probes, 2000) ? port_net_receive_frame((int)far_probes, &asked, question, sizeof(question), &asker) : -1;
	check(size == 8 && asked.kind == PORT_NET_FRAME_QOS_PROBE && question[5] == 0, "outsiders: the other machine gets the probe");
	BYTE answer[14 + 4];
	memset(answer, 0, sizeof(answer));
	memcpy(answer, question, 6);
	answer[6] = 1;
	answer[12] = 4;
	memcpy(answer + 14, "true", 4);
	send_forged(here, probe_port, PORT_NET_FRAME_QOS_REPLY, &far_machine, &second_kid, answer, sizeof(answer));
	XNetGetEthernetLinkStatus();
	check(probe && probe->axnqosinfo[0].cProbesRecv == 0, "outsiders: an answer under another key is not taken");
	send_forged(here, probe_port, PORT_NET_FRAME_QOS_REPLY, &far_machine, &kid, answer, sizeof(answer));
	XNetGetEthernetLinkStatus();
	check(probe && probe->axnqosinfo[0].cProbesRecv == 1 && probe->axnqosinfo[0].cbData == 4 &&
		memcmp(probe->axnqosinfo[0].pbData, "true", 4) == 0, "outsiders: the machine's own answer is");
	XNetQosRelease(probe);

	/* a wait that signals cut short ends in its time */
	int waited = port_test_interrupted_wait((int)s, 200);
	check(waited >= 190 && waited < 900, "a wait of 200 ms cut short by signals for a second still takes 200 ms");

	closesocket(s);
	closesocket(far_probes);
	XNetUnregisterKey(&kid);
	set_base(0);
}

/* a frame of the asking copy, then every probe that has come to the other
   machine's port s: how many came, and which (a bit each) asked for the
   data; the last one's first 6 bytes, which an answer gives back */
static int probes_come(long s, BYTE *question, unsigned *seen, unsigned *wanting)
{
	int count = 0;
	XNetGetEthernetLinkStatus();
	while (wait_readable(s, 0))
	{
		port_net_frame frame;
		port_net_address from;
		BYTE body[64];
		if (port_net_receive_frame((int)s, &frame, body, sizeof(body), &from) != 8 || frame.kind != PORT_NET_FRAME_QOS_PROBE)
			break;
		memcpy(question, body, 6);
		*seen |= 1u << body[5];
		if (body[6])
			*wanting |= 1u << body[5];
		count++;
	}
	return count;
}

/* the other machine's answer to a probe, with the data ("true") when
   data is 1; 0 says that it has none and 2 that it gives none now */
static void probe_answer(unsigned port, const XNADDR *machine, const XNKID *kid, const BYTE *question, int data)
{
	BYTE answer[14 + 4];
	memset(answer, 0, sizeof(answer));
	memcpy(answer, question, 6);
	answer[6] = (BYTE)data;
	answer[12] = data == 1 ? 4 : 0;
	memcpy(answer + 14, "true", 4);
	if (data == 1)
		send_forged(0x7f000001UL, port, PORT_NET_FRAME_QOS_REPLY, machine, kid, answer, 14 + 4);
	else
		send_forged(0x7f000001UL, port, PORT_NET_FRAME_QOS_REPLY, machine, kid, answer, 14);
}

/* Probes on a network that loses datagrams: another machine whose port the
   test reads leaves out answers of its choice, and then a link that drops
   three datagrams in ten (PORT_ONLINE_LAG) between this copy and itself */
static void probes_lost(void)
{
	unsigned base = 0, far_base = 0;
	check(port_test_free_base(&base) == 0 && port_test_free_base(&far_base) == 0 && base != far_base, "lost probes: two bases");
	set_base(far_base);
	long far_probes = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address any_probes = test_ipv4(0, 1002);
	check(far_probes != -1 && bind(far_probes, (const sockaddr *)&any_probes, 0x10) == 0, "lost probes: the other machine's port");
	XNetCleanup();
	set_base(base);
	unsigned port = base + 1002u;
	const XNADDR far_machine = test_console_address(0x7f000001UL, far_base);
	XNKID kid;
	XNKEY key;
	check(XNetCreateKey(&kid, &key) == 0 && XNetRegisterKey(&kid, &key) == 0, "lost probes: a session's key");
	const XNADDR *addresses[1] = { &far_machine };
	const XNKID *kids[1] = { &kid };
	const XNKEY *keys[1] = { &key };
	BYTE question[8];

	/* 8 probes (network_observer_channel_probe 0x77480); the first two and
	   the fifth are lost */
	XNQOS *probe = NULL;
	unsigned start = port_net_milliseconds(), first = 0, last = 0, seen = 0, wanting = 0;
	bool early = false, one_by_one = true;
	check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && probe, "lost probes: a lookup of 8");
	const XNQOSINFO *info = probe ? &probe->axnqosinfo[0] : NULL;
	while (info && probe->cxnqosPending && port_net_milliseconds() - start < 4000)
	{
		int count = probes_come(far_probes, question, &seen, &wanting);
		one_by_one = one_by_one && count <= 1;
		if (count)
		{
			last = port_net_milliseconds() - start;
			if (question[5] == 0)
				first = last;
			if (question[5] > 1 && question[5] != 4)
				probe_answer(port, &far_machine, &kid, question, 1);
			if (question[5] == 2)
			{
				XNetGetEthernetLinkStatus();
				early = qos_status(probe, 0) == 2 && info->cProbesRecv == 1 && info->cbData == 4 && info->wRttMedInMsecs < 100;
			}
		}
		port_test_sleep(5);
	}
	unsigned took = port_net_milliseconds() - start;
	check(seen == 0xff && one_by_one && last - first >= 600 && last < 1500, "lost probes: the 8 come one at a time, over most of a second");
	check(wanting == 7, "lost probes: each asks for the data until it has come");
	check(early, "lost probes: the first answer's data and round trip are there at once (partial, 2)");
	check(info && qos_status(probe, 0) == 5 && info->cProbesXmit == 8 && info->cProbesRecv == 5 && took >= 1900 && took < 3000,
		"lost probes: 8 sent, 5 answered, complete after 2 seconds");
	check(info && info->wRttMinInMsecs <= info->wRttMedInMsecs && info->wRttMedInMsecs < 100,
		"lost probes: a round trip counts from its own probe, not from the lookup");
	XNetQosRelease(probe);

	/* no probes, only the data (session_state_joining_update_lookup 0x6f4b0): the question
	   goes out again until the data comes, or the word that there is none */
	for (int none = 0; none < 2; none++)
	{
		XNQOS *data_only = NULL;
		seen = wanting = 0;
		start = port_net_milliseconds();
		check(XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, 0, 4096, 0, 0, &data_only) == 0 && data_only, "lost probes: a lookup of none");
		while (data_only && data_only->cxnqosPending && port_net_milliseconds() - start < 4000)
		{
			if (probes_come(far_probes, question, &seen, &wanting) && question[5] > 0)
				probe_answer(port, &far_machine, &kid, question, question[5] == 1 ? 2 : !none);
			port_test_sleep(5);
		}
		took = port_net_milliseconds() - start;
		check(data_only && seen == 7 && wanting == 7 && qos_status(data_only, 0) == 5 && took >= 450 && took < 1500 &&
			data_only->axnqosinfo[0].cbData == (none ? 0 : 4),
			none ? "lost probes: a machine without data says so, and the lookup ends" :
			"lost probes: asked again after a loss and after \"later\", the data comes and the lookup ends");
		XNetQosRelease(data_only);
	}
	closesocket(far_probes);

	/* three in ten lost each way: half of the probes come back */
	XNADDR own;
	XNetGetTitleXnAddr(&own);
	addresses[0] = &own;
	check(XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		XNetQosListen(&kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0, "lost probes: this copy listens");
	port_test_setenv("PORT_ONLINE_LAG", "0,0,300");
	set_base(base);
	for (int probes = 0; probes <= 8; probes += 8)
	{
		XNQOS *lookups[8];
		int with_data = 0, answered = 0, out = 0;
		bool complete = true;
		for (int i = 0; i < 8; i++)
			XNetQosLookup(1, addresses, kids, keys, 0, 0, 0, (DWORD)probes, 16384, 0, 0, &lookups[i]);
		for (int i = 0; i < 8; i++)
		{
			complete = qos_wait(lookups[i], 4000) && complete;
			if (!lookups[i])
				continue;
			with_data += lookups[i]->axnqosinfo[0].cbData == sizeof(test_description);
			answered += lookups[i]->axnqosinfo[0].cProbesRecv;
			out += lookups[i]->axnqosinfo[0].cProbesXmit;
			XNetQosRelease(lookups[i]);
		}
		check(complete && with_data >= 6, "lost probes: with three datagrams in ten lost, the data still comes");
		if (probes)
			check(out == 64 && answered >= 12 && answered <= 52, "lost probes: and about half of the probes are answered");
	}
	port_test_setenv("PORT_ONLINE_LAG", NULL);
	XNetQosListen(&kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
	XNetUnregisterKey(&kid);
	set_base(0);
}

/* the link's broadcast endpoint as network_link_open_endpoint 0x92ae0
   opens it (any address, the game's port 1001, no blocking, broadcast on)
   under the base set now; -1 when it cannot be */
static long broadcast_endpoint(bool broadcast)
{
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	LONG one = 1;
	test_socket_address any = test_ipv4(0, 1001);
	if (s != -1 && ((broadcast && setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&one, sizeof(one)) != 0) ||
		bind(s, (const sockaddr *)&any, 0x10) != 0))
	{
		closesocket(s);
		s = -1;
	}
	return s;
}

/* a base whose game port 1001 is free on this machine */
static bool free_link_base(unsigned *base)
{
	unsigned short port = 0;
	for (int tries = 0; tries < 20; tries++)
		if (port_test_free_udp_port(&port) == 0 && port > 1001)
		{
			*base = port - 1001u;
			return true;
		}
	return false;
}

/* The system link broadcasts: system_link_search_update 0xb2ea0 sends its session
   query, and network_message_handler_answer_search 0x93fa0 the answer, to 255.255.255.255 on
   the game's port 1001. Natively a broadcast goes to the host's broadcast
   address for the port's network (127.255.255.255 for 127.0.0.1), at this
   copy's base and each base PORT_ONLINE_LINK_BASES names. Three copies'
   endpoints in one process: this one's, a listed copy's and an unlisted
   one's. (system_link_test.py runs the game's own query and answer
   between two processes.) */
static void broadcasts(void)
{
	unsigned own = 0, listed = 0, unlisted = 0;
	check(free_link_base(&own) && free_link_base(&listed) && free_link_base(&unlisted) &&
		own != listed && own != unlisted && listed != unlisted, "broadcasts: three bases with port 1001 free");
	set_base(listed);
	long s_listed = broadcast_endpoint(true);
	set_base(unlisted);
	long s_unlisted = broadcast_endpoint(true);
	char list[64];
	sprintf(list, "x,%u,70000,%u", listed, listed);
	port_test_setenv("PORT_ONLINE_LINK_BASES", list);
	set_base(own);
	long s_own = broadcast_endpoint(true);
	check(s_own != -1 && s_listed != -1 && s_unlisted != -1, "broadcasts: three endpoints on port 1001, one per base");

	static const char query[] = "session query";
	test_socket_address everyone = test_ipv4(0xffffffffUL, 1001);
	check(sendto(s_own, query, sizeof(query), 0, (const sockaddr *)&everyone, 0x10) == (int)sizeof(query),
		"sendto 255.255.255.255:1001: all the bytes");
	char buffer[64];
	test_socket_address from;
	memset(buffer, 0, sizeof(buffer));
	check(receive_one(s_listed, buffer, sizeof(buffer), &from) == (int)sizeof(query) &&
		memcmp(buffer, query, sizeof(query)) == 0, "a listed copy's base gets it (PORT_ONLINE_LINK_BASES; junk entries skipped)");
	check(from.port == htons(1001) && from.ipv4_address == htonl(test_loopback),
		"from the sender's game port 1001 (less the sender's base) at 127.0.0.1");
	check(receive_one(s_own, buffer, sizeof(buffer), &from) == (int)sizeof(query),
		"this copy's own base gets it too, as a console hears its own broadcast");
	check(!wait_readable(s_listed, 50), "the listed base gets it once (a base listed twice is sent once)");
	check(!wait_readable(s_unlisted, 300), "a base not listed does not get it");

	/* PORT_ONLINE_BROADCAST names the address; one that does not read is
	   left out */
	port_test_setenv("PORT_ONLINE_BROADCAST", "127.0.0.1");
	set_base(own);
	check(sendto(s_own, query, sizeof(query), 0, (const sockaddr *)&everyone, 0x10) == (int)sizeof(query) &&
		receive_one(s_listed, buffer, sizeof(buffer), &from) == (int)sizeof(query) &&
		receive_one(s_own, buffer, sizeof(buffer), &from) == (int)sizeof(query),
		"PORT_ONLINE_BROADCAST=127.0.0.1: sent there, to both bases");
	port_test_setenv("PORT_ONLINE_BROADCAST", "next door");
	set_base(own);
	check(sendto(s_own, query, sizeof(query), 0, (const sockaddr *)&everyone, 0x10) == (int)sizeof(query) &&
		receive_one(s_listed, buffer, sizeof(buffer), &from) == (int)sizeof(query) &&
		receive_one(s_own, buffer, sizeof(buffer), &from) == (int)sizeof(query),
		"an unreadable PORT_ONLINE_BROADCAST is left out (127.255.255.255 again)");
	port_test_setenv("PORT_ONLINE_BROADCAST", NULL);

	/* without the broadcast option the host refuses (the game always sets
	   it, 0x92ae0) */
	port_test_setenv("PORT_ONLINE_LINK_BASES", NULL);
	set_base(own);
	long quiet = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address any = test_ipv4(0, 0);
	check(quiet != -1 && bind(quiet, (const sockaddr *)&any, 0x10) == 0 &&
		sendto(quiet, query, sizeof(query), 0, (const sockaddr *)&everyone, 0x10) == -1 && other_reason(),
		"without SO_BROADCAST a broadcast fails with the host's own reason");
	closesocket(quiet);

	/* with the link down there is nowhere to send it */
	port_test_setenv("PORT_ONLINE_ADDRESS", "off");
	set_base(own);
	check(sendto(s_own, query, sizeof(query), 0, (const sockaddr *)&everyone, 0x10) == -1 &&
		WSAGetLastError() == WSAEHOSTUNREACH, "with the link down a broadcast has no route (WSAEHOSTUNREACH)");
	port_test_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	closesocket(s_own);
	closesocket(s_listed);
	closesocket(s_unlisted);
	set_base(0);
}

/* ---- voice ---- */

/* the game's side of the engine, as c_voice_xhv is (network_voice.cpp):
   it keeps what the callbacks tell it */
class c_test_voice : public ITitleXHV
{
public:
	HRESULT __stdcall LocalChatDataReady(DWORD port, DWORD size, void *data)
	{
		if (size != 10 || port > 3)
			bad_frames++;
		else if (frames[port] < 64)
			memcpy(kept[port][frames[port]], data, 10);
		if (port <= 3)
			frames[port]++;
		if (size == 10 && relayed < 256)
			memcpy(relay[relayed++], data, 10);
		return S_OK;
	}
	HRESULT __stdcall CommunicatorStatusUpdate(DWORD port, XHV_VOICE_COMMUNICATOR_STATUS status)
	{
		updates++;
		last_port = port;
		last_status = status;
		return S_OK;
	}
	HRESULT __stdcall SpeechRecognized(DWORD port, XHV_SR_ITEM *items, DWORD item_count) { (void)port; (void)items; (void)item_count; return E_NOTIMPL; }
	HRESULT __stdcall MicrophoneRawDataReady(DWORD port, DWORD size, void *data, BOOL *voice_detected) { (void)port; (void)size; (void)data; (void)voice_detected; return E_NOTIMPL; }
	/* as c_voice_xhv's (0x55640, 0x55680): what was recorded, and the flag
	   the game sets when a play or a recording begins goes clear */
	HRESULT __stdcall VoiceMailDataReady(DWORD port, DWORD duration, DWORD size)
	{
		mail++;
		ready++;
		mail_port = port;
		mail_duration = duration;
		mail_size = size;
		if (port <= 3)
			mail_active[port] = false;
		return S_OK;
	}
	HRESULT __stdcall VoiceMailStopped(DWORD port)
	{
		mail++;
		stopped++;
		mail_port = port;
		if (port <= 3)
			mail_active[port] = false;
		return S_OK;
	}

	DWORD frames[4];
	BYTE kept[4][64][10];
	BYTE relay[256][10];   /* every frame, until voice_sound's loop takes it */
	DWORD relayed;
	DWORD bad_frames;
	DWORD updates;
	DWORD last_port;
	XHV_VOICE_COMMUNICATOR_STATUS last_status;
	DWORD mail;
	DWORD ready;
	DWORD stopped;
	DWORD mail_port;
	DWORD mail_duration;
	DWORD mail_size;
	bool mail_active[4];
};

static c_test_voice test_voice;

static XUID test_talker(DWORD id)
{
	/* as voice_xuid builds it: a player's index, the rest clear */
	XUID xuid;
	memset(&xuid, 0, sizeof(xuid));
	xuid.qwUserID = id;
	return xuid;
}

/* the engine made and set up as voice_xhv_create 0x55810 does it */
static XHVEngine *test_voice_create(DWORD remote_talkers)
{
	XHV_RUNTIME_PARAMS parameters;
	XHVEngine *engine = NULL;
	memset(&parameters, 0, sizeof(parameters));
	parameters.dwMaxRemoteTalkers = remote_talkers;
	parameters.dwMaxLocalTalkers = 4;
	parameters.dwMaxCompressedBuffers = 5;
	parameters.dwEffectsStartIndex = 11;
	parameters.dwOutOfSyncThreshold = 32;
	memset(&test_voice.frames, 0, sizeof(c_test_voice) - ((char *)&test_voice.frames - (char *)&test_voice));
	if (FAILED(XHVEngineCreate(&parameters, &engine)) || !engine)
		return NULL;
	for (DWORD mode = 0; mode < 4; mode++)
		engine->EnableProcessingMode(NULL);   /* the engine tells the modes apart by nothing: any value does */
	engine->SetCallbackInterface(&test_voice);
	engine->SetMaxPlaybackStreamsCount(15);
	for (DWORD port = 0; port < 4; port++)
	{
		engine->RegisterLocalTalker(port);
		engine->SetProcessingMode(port, NULL);
	}
	return engine;
}

static bool test_headset(XHVEngine *engine, DWORD port)
{
	XHV_LOCAL_TALKER_STATUS status;
	status.communicatorStatus = XHV_VOICE_COMMUNICATOR_STATUS_REMOVED;
	engine->GetLocalTalkerStatus(port, &status);
	return status.communicatorStatus == XHV_VOICE_COMMUNICATOR_STATUS_INSERTED;
}

/* a frame as the far end's game hands it over: the engine's number, then
   the nine bytes of the headset's frame kept at payload (the scripted
   numbers in those tell the headset's ear the talker's order) */
static bool test_send(XHVEngine *engine, XUID talker, unsigned int number, DWORD payload)
{
	BYTE frame[10];
	frame[0] = (BYTE)number;
	memcpy(frame + 1, test_voice.kept[0][payload] + 1, PORT_VOICE_HEADSET_SIZE);
	return SUCCEEDED(engine->SubmitIncomingVoicePacket(talker, frame, 10));
}

/* frames of a talker in the order given: number base + payload */
static bool test_send_all(XHVEngine *engine, XUID talker, unsigned int base, const DWORD *order, DWORD count)
{
	bool taken = true;
	for (DWORD i = 0; i < count; i++)
		taken = test_send(engine, talker, base + order[i], order[i]) && taken;
	return taken;
}

static port_voice_order test_order(DWORD talker)
{
	port_voice_order order;
	memset(&order, 0xff, sizeof(order));
	if (port_voice_order_of(talker, &order) != 0)
		memset(&order, 0xff, sizeof(order));
	return order;
}

static port_voice_heard test_ear(DWORD talker)
{
	port_voice_heard heard;
	memset(&heard, 0, sizeof(heard));
	port_voice_heard_from(talker, &heard);
	return heard;
}

/* the talker afresh: the engine forgets its order and the ear its run */
static void test_anew(XHVEngine *engine, XUID talker)
{
	engine->UnregisterRemoteTalker(talker);
	engine->RegisterRemoteTalker(talker);
	port_voice_heard_anew((unsigned int)talker.qwUserID);
}

/* a member of the game that sends speech faster than anyone can talk, and
   frames made to spoil the decoder */
static void voice_flood(XHVEngine *engine)
{
	XUID talker = test_talker(14);
	port_voice_heard before = test_ear(14);
	check(SUCCEEDED(engine->RegisterRemoteTalker(talker)), "voice flood: a talker");
	unsigned int began = port_net_milliseconds();
	bool taken = true;
	for (int i = 0; i < 5000; i++)
	{
		BYTE frame[10] = { (BYTE)i, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
		taken = SUCCEEDED(engine->SubmitIncomingVoicePacket(talker, frame, sizeof(frame))) && taken;
	}
	unsigned int most = 512 + (port_net_milliseconds() - began) / 20 + 1;
	port_voice_heard after = test_ear(14);
	unsigned int played = after.frames + after.unknown - before.frames - before.unknown;
	check(taken && played >= 512 && played <= most, "voice flood: of 5,000 frames at once, 100 seconds of talk, no more than 10 seconds' are played");
	port_test_sleep(100);
	for (int i = 0; i < 3; i++)
	{
		BYTE frame[10] = { (BYTE)(played + (unsigned int)i), 1, 2, 3, 4, 5, 6, 7, 8, 9 };
		engine->SubmitIncomingVoicePacket(talker, frame, sizeof(frame));
	}
	before = after;
	after = test_ear(14);
	check(after.frames + after.unknown - before.frames - before.unknown == 3, "voice flood: and the talk after it is played again");
	engine->UnregisterRemoteTalker(talker);
	check(port_test_codec_recovers() == 1, "voice: a talker is heard again after frames made to run the decoder past every number");
}

/* voice mail, driven as the voice message screen drives it (record
   0x2c9532, stop_recording 0x2c95ac, play 0x2c961d, stop_playing 0x2c9677,
   through voice_xhv_record_voice_mail 0x55520 and
   voice_xhv_play_voice_mail 0x554c0): ports 0 and 2 have a headset */
static void voice_mail(XHVEngine *engine)
{
	static BYTE message[0x499a];   /* the message's buffer, g_voice_message_data */
	DWORD calls = test_voice.mail;
	check(FAILED(engine->VoiceMailRecord(1, 15000, sizeof(message), message)) && FAILED(engine->VoiceMailRecord(4, 15000, sizeof(message), message)) &&
		FAILED(engine->VoiceMailRecord(0, 15000, 44, message)) && test_voice.mail == calls,
		"voice mail: no recording without a headset, past port 3, or without room for a frame");

	/* record: the frames go to the message, not to chat */
	memset(message, 0, sizeof(message));
	DWORD chat = test_voice.frames[0], captured = port_voice_captured(0);
	check(SUCCEEDED(engine->VoiceMailRecord(0, 15000, sizeof(message), message)) && test_voice.mail == calls,
		"voice mail: VoiceMailRecord succeeds on a port with a headset, and no callback comes from it");
	test_voice.mail_active[0] = true;
	check(FAILED(engine->VoiceMailRecord(0, 15000, sizeof(message), message)) && FAILED(engine->VoiceMailPlay(0, sizeof(message), message, TRUE)),
		"voice mail: while it records, neither a second recording nor a play begins");
	port_voice_talk(0, 1);
	for (int i = 0; i < 19; i++)
	{
		port_test_sleep(16);
		engine->DoWork();
	}
	port_voice_talk(0, 0);
	DWORD recorded = port_voice_captured(0) - captured;
	check(test_voice.frames[0] == chat && test_voice.mail_active[0] && recorded >= 10 && recorded <= 19,
		"voice mail: about 300 ms of talk go to the message, none to chat, and it still records");
	check(SUCCEEDED(engine->VoiceMailStop(0)) && test_voice.ready == 1 && test_voice.mail_port == 0 && !test_voice.mail_active[0],
		"voice mail: VoiceMailStop ends it and makes VoiceMailDataReady at once (the game waits for nothing after its stop)");
	DWORD size = test_voice.mail_size, time = test_voice.mail_duration;
	check(time == recorded * 20 && size == 44 + recorded * 9,
		"voice mail: the time is 20 ms a frame, the size a 44-byte header and 9 bytes a frame");
	check(!memcmp(message, "RIFF", 4) && !memcmp(message + 8, "WAVE", 4) && !memcmp(message + 12, "fmt ", 4) &&
		(DWORD)(message[4] | message[5] << 8 | message[6] << 16 | message[7] << 24) == size - 8,
		"voice mail: the message is a RIFF file the game takes as one (voice_data_is_wave 0x53db0)");
	calls = test_voice.mail;
	check(SUCCEEDED(engine->VoiceMailStop(0)) && SUCCEEDED(engine->VoiceMailStop(1)) && SUCCEEDED(engine->VoiceMailStop(7)) &&
		test_voice.mail == calls, "voice mail: a stop with nothing under way succeeds and makes no callback");
	engine->DoWork();
	check(test_voice.frames[0] == chat, "voice mail: and a port that stopped recording, silent, gives chat nothing");

	/* play it back on the headset */
	port_voice_heard_anew(PORT_VOICE_MAIL_EAR);
	port_voice_heard before = test_ear(PORT_VOICE_MAIL_EAR);
	DWORD stopped = test_voice.stopped;
	check(SUCCEEDED(engine->VoiceMailPlay(0, size, message, FALSE)), "voice mail: VoiceMailPlay takes the recording");
	test_voice.mail_active[0] = true;
	unsigned int began = port_net_milliseconds();
	for (int i = 0; i < 300 && test_voice.mail_active[0]; i++)
	{
		port_test_sleep(10);
		engine->DoWork();
	}
	unsigned int took = port_net_milliseconds() - began;
	port_voice_heard after = test_ear(PORT_VOICE_MAIL_EAR);
	check(after.frames - before.frames == recorded && after.lost == before.lost && after.out_of_order == before.out_of_order &&
		after.unknown == before.unknown && after.speakers == before.speakers && after.port == 0,
		"voice mail: the headset of port 0 plays every frame of it, in order, none changed");
	check(test_voice.stopped == stopped + 1 && !test_voice.mail_active[0] && took + 20 >= time && took <= time + 200,
		"voice mail: VoiceMailStopped comes once, at the end, about as long after as the recording took");

	/* a port with no headset plays only when the game forces it, on the speakers */
	check(FAILED(engine->VoiceMailPlay(1, size, message, FALSE)), "voice mail: no play on a port with no headset, unforced");
	before = test_ear(PORT_VOICE_MAIL_EAR + 1);
	stopped = test_voice.stopped;
	check(SUCCEEDED(engine->VoiceMailPlay(1, size, message, TRUE)), "voice mail: forced, it plays (voice_play_voice_mail 0x538e0 forces a port that cannot talk)");
	for (int i = 0; i < 5; i++)
	{
		port_test_sleep(16);
		engine->DoWork();
	}
	check(SUCCEEDED(engine->VoiceMailStop(1)) && test_voice.stopped == stopped + 1 && test_voice.mail_port == 1,
		"voice mail: VoiceMailStop ends a play and makes VoiceMailStopped");
	after = test_ear(PORT_VOICE_MAIL_EAR + 1);
	DWORD played = after.frames - before.frames;
	engine->DoWork();
	check(played >= 2 && played < recorded && after.speakers - before.speakers == played && test_ear(PORT_VOICE_MAIL_EAR + 1).frames == after.frames,
		"voice mail: the part played went to the speakers, and nothing after the stop");

	/* on the speakers, a message's frames go to the speakers' voice as the
	   talker PORT_VOICE_MAIL_EAR + the port, which starts on:
	   the scripted headset's frames carry no speech and are not fed; a
	   message of speech is, decoded */
	{
		static BYTE speech[sizeof(message)];
		const port_test_speakers *speakers = port_test_speakers_get();
		unsigned int talker = PORT_VOICE_MAIL_EAR + 1;
		unsigned int frames = port_voice_speakers_fed(talker), fed = speakers->fed[talker];
		check(frames == 0, "speakers: the message of the scripted headset's frames fed the speakers nothing");
		/* the recorded message's header, and speech in place of its frames
		   (a loop: the compiler layer sends a copy of a size not known
		   here to the runtime, which this test does not link) */
		for (DWORD i = 0; i < size; i++)
			speech[i] = i < 44 ? message[i] : 0x37;
		check(SUCCEEDED(engine->VoiceMailPlay(1, size, speech, TRUE)), "speakers: a message of speech sent to the speakers plays");
		for (int i = 0; i < 5; i++)
		{
			port_test_sleep(16);
			engine->DoWork();
		}
		engine->VoiceMailStop(1);
		frames = port_voice_speakers_fed(talker) - frames;
		check(frames >= 2 && speakers->fed[talker] == fed + frames * 160 && speakers->on[talker],
			"speakers: its frames are fed, decoded, as the talker 16 plus the port, which is on from the start (sound_voice_feed)");
	}
	stopped = test_voice.stopped;
	check(SUCCEEDED(engine->VoiceMailPlay(0, size, message, FALSE)) && SUCCEEDED(engine->VoiceMailPlay(0, size, message, FALSE)) &&
		test_voice.stopped == stopped + 1 && SUCCEEDED(engine->VoiceMailStop(0)) && test_voice.stopped == stopped + 2,
		"voice mail: a second play ends the first one (VoiceMailStopped) and begins anew");

	/* a buffer in any other format is not played */
	BYTE other[64];
	memcpy(other, message, sizeof(other));
	other[20] = 1;
	other[21] = 0;
	calls = test_voice.mail;
	BYTE empty[64];
	memset(empty, 0, sizeof(empty));
	check(FAILED(engine->VoiceMailPlay(0, sizeof(other), other, TRUE)) && FAILED(engine->VoiceMailPlay(0, sizeof(empty), empty, TRUE)) &&
		FAILED(engine->VoiceMailPlay(0, 40, message, TRUE)) && test_voice.mail == calls,
		"voice mail: a message in another format, or too short, fails as offline and makes no callback");

	/* the longest time the game gives, and the buffer's end */
	DWORD ready = test_voice.ready;
	memset(message, 0, sizeof(message));
	check(SUCCEEDED(engine->VoiceMailRecord(0, 200, sizeof(message), message)), "voice mail: a recording of at most 200 ms");
	port_voice_talk(0, 1);
	for (int i = 0; i < 60 && test_voice.ready == ready; i++)
	{
		port_test_sleep(16);
		engine->DoWork();
	}
	port_voice_talk(0, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_duration == 200 && test_voice.mail_size == 44 + 10 * 9,
		"voice mail: ends by itself after 10 frames, with VoiceMailDataReady from DoWork");
	BYTE small[44 + 5 * 9];
	ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(2, 15000, sizeof(small), small)), "voice mail: a recording into room for 5 frames, on port 2");
	port_voice_talk(2, 1);
	for (int i = 0; i < 60 && test_voice.ready == ready; i++)
	{
		port_test_sleep(16);
		engine->DoWork();
	}
	port_voice_talk(2, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_port == 2 && test_voice.mail_duration == 100 && test_voice.mail_size == sizeof(small),
		"voice mail: ends by itself when the buffer is full");
	ready = test_voice.ready;
	unsigned int begun = port_net_milliseconds();
	check(SUCCEEDED(engine->VoiceMailRecord(0, 100, sizeof(message), message)), "voice mail: a recording of at most 100 ms that nobody talks into");
	for (int i = 0; i < 60 && test_voice.ready == ready; i++)
	{
		port_test_sleep(16);
		engine->DoWork();
	}
	unsigned int lasted = port_net_milliseconds() - begun;
	check(test_voice.ready == ready + 1 && test_voice.mail_duration == 0 && test_voice.mail_size == 44 && lasted >= 350 && lasted <= 600,
		"voice mail: ends by itself a quarter of a second after its longest time, empty");
	port_voice_talk(0, 1);
	engine->DoWork();
	port_test_sleep(30);
	ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(0, 10, sizeof(message), message)), "voice mail: room for less than a frame");
	engine->DoWork();
	port_voice_talk(0, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_duration == 0 && test_voice.mail_size == 44,
		"voice mail: a waiting 20 ms frame cannot fit in 10 ms");

	ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(0, 0xffffff06u, sizeof(message), message)), "voice mail: a long time limit");
	engine->DoWork();
	check(test_voice.ready == ready, "voice mail: adding the grace period does not end a long recording at once");
	engine->VoiceMailStop(0);
	check(SUCCEEDED(engine->VoiceMailRecord(0, 15000, sizeof(message), message)), "voice mail: a recording under way when the engine goes");
}

static void voice(void)
{
	XNetStartupParams parameters = test_parameters();
	DWORD count;
	XUID talkers[30];

	/* no headset in the settings: as offline */
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
	port_test_setenv("PORT_ONLINE_HEADSET_TALK", NULL);
	XNetStartup(&parameters);
	XHVEngine *engine = test_voice_create(15);
	check(engine != NULL, "voice: the engine is created");
	if (!engine)
		return;
	check(!test_headset(engine, 0) && !test_headset(engine, 1) && !test_headset(engine, 2) && !test_headset(engine, 3),
		"voice: without PORT_ONLINE_HEADSET no port has a headset");
	port_voice_talk(0, 1);
	port_test_sleep(60);
	engine->DoWork();
	check(test_voice.frames[0] == 0 && test_voice.updates == 0, "voice: and the engine makes no callback");
	port_voice_talk(0, 0);
	count = 30;
	check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 0, "voice: no remote talkers yet");
	check(engine->Release() == 0, "voice: release");

	/* a headset on port 0 */
	port_test_setenv("PORT_ONLINE_HEADSET", "0");
	XNetStartup(&parameters);
	engine = test_voice_create(15);
	check(engine && test_headset(engine, 0) && !test_headset(engine, 1) && !test_headset(engine, 2) && !test_headset(engine, 3),
		"voice: PORT_ONLINE_HEADSET=0 gives port 0 a headset and no other (voice_xhv_create 0x55810)");
	if (!engine)
		return;
	port_test_sleep(60);
	engine->DoWork();
	check(test_voice.frames[0] == 0 && test_voice.updates == 0, "voice: a headset that does not talk gives no frame");

	/* it talks for 400 ms, with the engine run every 16 ms as a frame does */
	port_voice_talk(0, 1);
	DWORD most = 0;
	for (int i = 0; i < 25; i++)
	{
		DWORD before = test_voice.frames[0];
		port_test_sleep(16);
		engine->DoWork();
		if (test_voice.frames[0] - before > most)
			most = test_voice.frames[0] - before;
	}
	port_voice_talk(0, 0);
	engine->DoWork();
	DWORD given = test_voice.frames[0];
	check(given >= 15 && given <= 24 && test_voice.bad_frames == 0,
		"voice: 400 ms of talk are about 20 frames of 10 bytes (LocalChatDataReady 0x555f0)");
	bool numbered = true;
	for (DWORD i = 0; i < given && i < 64; i++)
		numbered = numbered && test_voice.kept[0][i][0] == (BYTE)i;
	check(numbered, "voice: each frame begins with the engine's running number for the port, from 0");
	check(most >= 1 && most <= 8, "voice: no more than 8 frames in one DoWork");
	check(port_voice_captured(0) == given && test_voice.frames[1] + test_voice.frames[2] + test_voice.frames[3] == 0,
		"voice: every frame the headset gave reached the callback, for port 0 only");
	port_test_sleep(60);
	engine->DoWork();
	check(test_voice.frames[0] == given, "voice: and none once the talk stops");

	/* the same frames come back as a remote talker's, as the far end's game
	   hands them over (voice_update_remote_talker 0x54410, then
	   voice_xhv_submit_packet 0x553b0) */
	XUID five = test_talker(5), six = test_talker(6);
	check(!engine->IsTalking(five), "voice: a talker not registered is not talking");
	check(FAILED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][0], 10)), "voice: nor are its frames taken");
	check(SUCCEEDED(engine->RegisterRemoteTalker(five)), "voice: RegisterRemoteTalker");
	count = 30;
	memset(talkers, 0xff, sizeof(talkers));
	check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 1 && XOnlineAreUsersIdentical(&talkers[0], &five),
		"voice: GetRemoteTalkers lists it, the id whole (voice_xhv_has_remote_talker 0x55130)");
	check(!engine->IsTalking(five), "voice: registered and silent: not talking");
	bool taken = true;
	DWORD sent = given < 64 ? given : 64;
	for (DWORD i = 0; i < sent; i++)
		taken = taken && SUCCEEDED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][i], 10));
	check(taken, "voice: SubmitIncomingVoicePacket takes each 10-byte frame");
	check(engine->IsTalking(five) != FALSE && !engine->IsTalking(six), "voice: IsTalking is true for that talker alone (voice_xhv_is_talking 0x551c0)");
	port_voice_heard heard;
	memset(&heard, 0, sizeof(heard));
	check(port_voice_heard_from(5, &heard) == 0 && heard.frames == sent && heard.lost == 0 && heard.out_of_order == 0 &&
		heard.unknown == 0 && heard.port == 0 && heard.last - heard.first == sent - 1,
		"voice: the headset heard every frame, in order, none changed");
	check(FAILED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][0], 9)), "voice: a frame of another size is refused");
	BYTE noise[10];
	memset(noise, 0x55, sizeof(noise));
	check(SUCCEEDED(engine->SubmitIncomingVoicePacket(five, noise, 10)) && port_voice_heard_from(5, &heard) == 0 &&
		heard.unknown == 1 && heard.frames == sent, "voice: a frame that is not the scripted headset's is taken and counted apart");
	port_test_sleep(320);
	check(!engine->IsTalking(five), "voice: 320 ms after its last frame the talker is no longer talking");
	XHV_VOICE_MASK mask = XHV_VOICE_MASK_ANONYMOUS;
	check(SUCCEEDED(engine->SetVoiceMask(0, &mask)) && SUCCEEDED(engine->SetMixBinMapping(five, 0, NULL)) &&
		SUCCEEDED(engine->SetPlaybackPriority(five, 0, 0)), "voice: mask, mix bins and priority are taken");

	/* the speakers, port 4: the game turns a talker on them
	   with priority 0 and off with -1, and gives the talker's mix bins for
	   them (voice_talker_apply_routes 0x57eb0, voice_talker_set_speaker_mix 0x58590); the host side
	   passes both on to the sound device's voice source and feeds it the
	   talker's frames of speech, decoded (here the tests' stand-in for the
	   voice source records the calls) */
	{
		XUID twelve = test_talker(12);
		const port_test_speakers *speakers = port_test_speakers_get();
		DWORD pairs[6] = {0, 0, 1, (DWORD)-600, 2, 0};
		struct
		{
			DWORD count;
			const void *pairs;
		} bins = {3, pairs};
		unsigned int routes = speakers->routes, enables = speakers->enables;
		check(SUCCEEDED(engine->SetMixBinMapping(twelve, PORT_VOICE_SPEAKERS, &bins)) && speakers->routes == routes + 1 &&
			speakers->route_talker == 12 && speakers->route_bins == (const void *)&bins &&
			SUCCEEDED(engine->SetMixBinMapping(twelve, 0, &bins)) && speakers->routes == routes + 1,
			"speakers: SetMixBinMapping on port 4 hands the talker's bins to the speakers' voice (sound_voice_route); on a headset's port it does not");
		unsigned int seen_bins[PORT_VOICE_SPEAKER_BINS] = {0};
		int seen_volumes[PORT_VOICE_SPEAKER_BINS] = {0};
		check(port_voice_speakers_bins(12, seen_bins, seen_volumes) == 3 && seen_bins[0] == 0 && seen_bins[1] == 1 &&
			seen_bins[2] == 2 && seen_volumes[0] == 0 && seen_volumes[1] == -600 && seen_volumes[2] == 0 &&
			port_voice_speakers_bins(11, NULL, NULL) == 0,
			"speakers: the host side keeps the last bins and volumes the game gave a talker for the speakers, for the tests");
		check(SUCCEEDED(engine->SetPlaybackPriority(twelve, 0, 0)) && speakers->enables == enables && !speakers->on[12] &&
			!port_voice_speakers_on(12) &&
			SUCCEEDED(engine->SetPlaybackPriority(twelve, PORT_VOICE_SPEAKERS, 0)) && speakers->enables == enables + 1 &&
			speakers->on[12] && port_voice_speakers_on(12),
			"speakers: priority 0 on port 4 turns the talker on (sound_voice_enable); on a headset's port it leaves the speakers alone");
		check(SUCCEEDED(engine->RegisterRemoteTalker(twelve)), "speakers: the talker is registered");
		BYTE speech[10], scripted[10];
		memset(speech, 0x37, sizeof(speech));
		speech[0] = 0;
		memcpy(scripted, test_voice.kept[0][0], sizeof(scripted));
		scripted[0] = 1;
		unsigned int fed = speakers->fed[12], frames = port_voice_speakers_fed(12);
		check(SUCCEEDED(engine->SubmitIncomingVoicePacket(twelve, speech, 10)) && speakers->fed[12] == fed + 160 &&
			speakers->last_count == 160 && port_voice_speakers_fed(12) == frames + 1,
			"speakers: a frame of speech from a talker that is on is fed, decoded: 160 samples, 20 ms at 8,000 a second (sound_voice_feed)");
		check(port_voice_speakers_held(12) == (speakers->fed[12] < 8000 ? speakers->fed[12] : 8000) && port_voice_speakers_held(12) >= 160 &&
			port_voice_speakers_held(20) == 0,
			"speakers: what the voice source holds of the talker and has not played is the host side's to read (sound_voice_held; the stand-in has no mixer)");
		check(SUCCEEDED(engine->SubmitIncomingVoicePacket(twelve, scripted, 10)) && speakers->fed[12] == fed + 160 &&
			port_voice_speakers_fed(12) == frames + 1,
			"speakers: a frame of the scripted headset carries no speech and is not fed");
		check(SUCCEEDED(engine->SetPlaybackPriority(twelve, PORT_VOICE_SPEAKERS, (XHV_PLAYBACK_PRIORITY)-1)) &&
			speakers->enables == enables + 2 && !speakers->on[12] && !port_voice_speakers_on(12) &&
			port_voice_speakers_on(PORT_VOICE_MAIL_EAR + 1),
			"speakers: priority -1 on port 4 turns the talker off (a voice mail talker is always on)");
		speech[0] = 2;
		check(SUCCEEDED(engine->SubmitIncomingVoicePacket(twelve, speech, 10)) && port_voice_speakers_fed(12) == frames + 2 &&
			speakers->fed[12] == fed + 160,
			"speakers: the frames still go to the voice source, which takes none while the talker is off");
		check(SUCCEEDED(engine->UnregisterRemoteTalker(twelve)), "speakers: the talker is unregistered");
	}
	check(SUCCEEDED(engine->UnregisterRemoteTalker(five)) && SUCCEEDED(engine->UnregisterRemoteTalker(six)),
		"voice: UnregisterRemoteTalker succeeds, registered or not");
	count = 30;
	check(SUCCEEDED(engine->GetRemoteTalkers(&count, talkers)) && count == 0 &&
		FAILED(engine->SubmitIncomingVoicePacket(five, test_voice.kept[0][0], 10)), "voice: and the talker is gone");

	/* the order: frames handed over shuffled, as the game's relay through
	   the host hands some of them over (up to 7 numbers and 84 ms late
	   with three and four machines); the headset must hear them in the
	   talker's order */
	XUID seven = test_talker(7);
	check(SUCCEEDED(engine->RegisterRemoteTalker(seven)) && test_order(7).runs == 0 && test_order(8).runs == 0xffffffffu,
		"voice order: a registered talker has counts, nothing yet; any other has none");
	{
		/* two frames of a later packet first, then a block reversed */
		static const DWORD relay[12] = { 0, 1, 6, 7, 2, 3, 4, 5, 8, 11, 10, 9 };
		port_voice_heard before = test_ear(7);
		check(test_send_all(engine, seven, 0, relay, 12), "voice order: twelve frames out of order are taken");
		port_voice_heard after = test_ear(7);
		port_voice_order order = test_order(7);
		check(after.frames - before.frames == 12 && after.out_of_order == before.out_of_order && after.lost == before.lost &&
			after.unknown == before.unknown && after.last - after.first == 11,
			"voice order: the headset hears all twelve in the talker's order, none lost");
		check(order.held == 4 && order.late == 0 && order.given_up == 0 && order.runs == 1,
			"voice order: four of them waited for an earlier one, none dropped, one run");
	}
	{
		/* a frame missing: the ones after it wait, then go out without it */
		static const DWORD first[5] = { 0, 1, 2, 3, 4 }, rest[4] = { 6, 7, 8, 9 };
		test_anew(engine, seven);
		port_voice_heard before = test_ear(7);
		test_send_all(engine, seven, 0, first, 5);
		test_send_all(engine, seven, 0, rest, 4);
		port_voice_heard waiting = test_ear(7);
		check(waiting.frames - before.frames == 5 && test_order(7).held == 4 && engine->IsTalking(seven) != FALSE,
			"voice order: with frame 5 missing, the four after it wait; the talker is talking");
		port_test_sleep(250);
		engine->DoWork();
		port_voice_heard after = test_ear(7);
		port_voice_order order = test_order(7);
		check(after.frames - before.frames == 9 && after.lost - before.lost == 1 && after.out_of_order == before.out_of_order &&
			order.given_up == 1, "voice order: after 200 ms DoWork gives frame 5 up and the four go out in order");
		check(test_send(engine, seven, 5, 5) && test_ear(7).frames == after.frames && test_ear(7).out_of_order == after.out_of_order &&
			test_order(7).late == 1, "voice order: frame 5 coming after that is dropped, not played out of order");
		check(test_send(engine, seven, 9, 9) && test_order(7).late == 2 && test_ear(7).frames == after.frames,
			"voice order: and so is a number that came before");
	}
	{
		/* a frame too far ahead to wait: the oldest places go first */
		test_anew(engine, seven);
		port_voice_heard before = test_ear(7);
		test_send(engine, seven, 0, 0);
		test_send(engine, seven, 2, 2);
		test_send(engine, seven, 18, 3);
		port_voice_heard after = test_ear(7);
		port_voice_order order = test_order(7);
		check(after.frames - before.frames == 2 && order.given_up == 1 && order.held == 2,
			"voice order: a frame 17 ahead plays frame 2 and gives frame 1 up (room for 15 waiting)");
		port_test_sleep(250);
		engine->DoWork();
		check(test_ear(7).frames - before.frames == 3 && test_order(7).given_up == 16 && test_ear(7).out_of_order == before.out_of_order,
			"voice order: after the wait it goes out too, 3 to 17 given up");
	}
	{
		/* a jump of 32 or more begins a new run (the game's out-of-sync
		   distance); what waited goes out first */
		test_anew(engine, seven);
		port_voice_heard before = test_ear(7);
		test_send(engine, seven, 0, 0);
		test_send(engine, seven, 1, 1);
		test_send(engine, seven, 3, 3);
		test_send(engine, seven, 40, 4);
		port_voice_heard after = test_ear(7);
		port_voice_order order = test_order(7);
		check(after.frames - before.frames == 4 && after.lost - before.lost == 1 && after.out_of_order == before.out_of_order &&
			order.runs == 2 && order.given_up == 1, "voice order: a jump of 39 begins a new run after the frame that waited");
		check(test_send(engine, seven, 41, 5) && test_ear(7).frames - before.frames == 5,
			"voice order: and the new run goes on from there");
	}
	{
		/* the numbers wrap at 256 */
		static const DWORD wrap[12] = { 0, 1, 4, 5, 2, 3, 6, 8, 7, 9, 11, 10 };
		test_anew(engine, seven);
		port_voice_heard before = test_ear(7);
		check(test_send_all(engine, seven, 250, wrap, 12), "voice order: frames numbered 250 to 255 and 0 to 5, shuffled, are taken");
		port_voice_heard after = test_ear(7);
		port_voice_order order = test_order(7);
		check(after.frames - before.frames == 12 && after.lost == before.lost && after.out_of_order == before.out_of_order &&
			order.runs == 1 && order.given_up == 0 && order.late == 0, "voice order: and heard in order across the wrap");
	}
	{
		/* after a silence, a run begins wherever the numbers are */
		test_anew(engine, seven);
		port_voice_heard before = test_ear(7);
		test_send(engine, seven, 10, 0);
		test_send(engine, seven, 11, 1);
		test_send(engine, seven, 12, 2);
		port_test_sleep(600);
		check(test_send(engine, seven, 8, 3) && test_ear(7).frames - before.frames == 4 && test_order(7).runs == 2 &&
			test_order(7).late == 0, "voice order: after 600 ms without a frame, a lower number begins a new run and plays");
	}
	check(SUCCEEDED(engine->UnregisterRemoteTalker(seven)) && port_voice_order_of(7, NULL) == -1,
		"voice order: an unregistered talker has no counts");

	/* the headset pulled out and put back while the engine runs */
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
	XNetStartup(&parameters);
	engine->DoWork();
	check(test_voice.updates == 1 && test_voice.last_port == 0 && test_voice.last_status == XHV_VOICE_COMMUNICATOR_STATUS_REMOVED,
		"voice: a headset taken away is reported once (CommunicatorStatusUpdate 0x555b0)");
	engine->DoWork();
	port_test_setenv("PORT_ONLINE_HEADSET", "0,2");
	XNetStartup(&parameters);
	engine->DoWork();
	check(test_voice.updates == 3 && test_headset(engine, 0) && test_headset(engine, 2) && !test_headset(engine, 1),
		"voice: and two put in are reported, one update each");

	voice_flood(engine);
	voice_mail(engine);
	check(engine->Release() == 0, "voice: release");

	/* the list is as long as the game asked for */
	engine = test_voice_create(2);
	check(engine && SUCCEEDED(engine->RegisterRemoteTalker(test_talker(1))) && SUCCEEDED(engine->RegisterRemoteTalker(test_talker(2))) &&
		SUCCEEDED(engine->RegisterRemoteTalker(test_talker(2))) && FAILED(engine->RegisterRemoteTalker(test_talker(3))),
		"voice: with room for 2 remote talkers the third is refused (and one registered twice is one)");
	if (engine)
		engine->Release();
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);
	XNetStartup(&parameters);
}

/* ---- the sound headset ---- */

/* what a run of the sound headset did */
struct s_sound_run
{
	DWORD given;      /* frames the microphone gave */
	DWORD most;       /* the most handed to the far end at once */
	bool talking;     /* the far end took the talker as talking meanwhile */
};

/* so many more talkers (test_talker 0 to 14, but for 5) say the same at the
   same time in the next run */
static DWORD sound_crowd;

/* the engine as two machines' at once: what its microphone gives comes
   back as the far talker's, every 83 ms together, as the game's sends
   bring it; frames whose number is in lost (a place in the order they
   were given) are left out */
static s_sound_run sound_run(XHVEngine *engine, XUID talker, unsigned int milliseconds, unsigned int talk_for, DWORD lost_from, DWORD lost_to,
	int port = 0)
{
	s_sound_run run;
	memset(&run, 0, sizeof(run));
	test_voice.relayed = 0;
	unsigned int start = port_net_milliseconds(), sent = start, now;
	port_voice_talk(port, 1);
	while ((now = port_net_milliseconds()) - start < milliseconds)
	{
		if (now - start >= talk_for)
			port_voice_talk(port, 0);
		engine->DoWork();
		if (now - sent >= 83)
		{
			sent = now;
			for (DWORD i = 0; i < test_voice.relayed; i++)
			{
				DWORD place = run.given + i;
				if (place < lost_from || place >= lost_to)
					engine->SubmitIncomingVoicePacket(talker, test_voice.relay[i], 10);
				for (DWORD k = 0; k < sound_crowd; k++)
					engine->SubmitIncomingVoicePacket(test_talker(k < 5 ? k : k + 1), test_voice.relay[i], 10);
			}
			if (test_voice.relayed > run.most)
				run.most = test_voice.relayed;
			run.given += test_voice.relayed;
			test_voice.relayed = 0;
			run.talking = run.talking || engine->IsTalking(talker);
		}
		port_test_sleep(16);
	}
	port_voice_talk(port, 0);
	return run;
}

static void sound_word(const char *spoken, const char *heard, int skip, int word, int alike_least, const char *what)
{
	int later = -1, alike = 0, loud = 0;
	bool read = port_test_heard(spoken, heard, skip, word, &later, &alike, &loud) == 0;
	check(read && alike >= alike_least && loud >= 60 && loud <= 140 && later >= 60 && later <= 500, what);
	if (!read || alike < alike_least || loud < 60 || loud > 140 || later < 60 || later > 500)
		printf("note: word %d: %d ms later, %d of 100 alike, %d of 100 as loud\n", word, later, alike, loud);
}

/* the sound headset's two settings, read at once (the port reads them at
   the next call after the secure layer starts) */
static void sound_settings(XHVEngine *engine, const char *microphone, const char *earpiece)
{
	XNetStartupParams parameters = test_parameters();
	port_test_setenv("PORT_ONLINE_HEADSET_MICROPHONE", microphone);
	port_test_setenv("PORT_ONLINE_HEADSET_EARPIECE", earpiece);
	XNetStartup(&parameters);
	if (engine)
		test_headset(engine, 0);
}

static void voice_sound(void)
{
	static const char spoken[] = "voice-spoken.wav", heard[] = "voice-heard.wav", wrong[] = "voice-wrong.wav", played[] = "voice-played.raw";
	check(port_test_speech(spoken, 8000) == 0 && port_test_speech(wrong, 11025) == 0, "sound: two sound files to speak");
	XUID five = test_talker(5);
	int sounding = 0;

	/* files at both ends */
	sound_settings(NULL, spoken, heard);
	XHVEngine *engine = test_voice_create(15);
	check(engine != NULL, "sound: the engine");
	if (!engine)
		return;
	engine->RegisterRemoteTalker(five);
	check(test_headset(engine, 0) && !test_headset(engine, 1), "sound: a microphone alone gives port 0 its headset");
	s_sound_run run = sound_run(engine, five, 4200, 3700, 0, 0);
	/* the two words are 1,700 ms of 3,600: 85 frames, and up to 15 after
	   and 2 before each */
	check(run.given >= 85 && run.given <= 125 && test_voice.bad_frames == 0, "sound: only the words are sent, not the pauses");
	check(run.talking && run.most <= 8, "sound: the far end takes the talker as talking");
	if (run.given < 85 || run.given > 125 || run.most > 8)
		printf("note: %lu frames given, at most %lu together\n", (unsigned long)run.given, (unsigned long)run.most);
	sound_settings(engine, spoken, NULL);
	int size = port_test_sound_size(heard, 44, &sounding);
	check(size >= 4100 * 8 && size <= 4400 * 8 && sounding >= 1600 * 8 && sounding <= 2600 * 8,
		"sound: the earpiece's file is as long as the run, and silent but for the words");
	if (size < 4100 * 8 || size > 4400 * 8 || sounding < 1600 * 8 || sounding > 2600 * 8)
		printf("note: %d samples, %d of them sound\n", size, sounding);
	sound_word(spoken, heard, 44, 0, 80, "sound: the first word is heard, its wave like the one spoken");
	sound_word(spoken, heard, 44, 1, 80, "sound: and the second");

	/* three frames in a row lost in the first word */
	sound_settings(engine, spoken, heard);
	engine->UnregisterRemoteTalker(five);
	engine->RegisterRemoteTalker(five);
	run = sound_run(engine, five, 4200, 3700, 20, 23);
	sound_settings(engine, spoken, NULL);
	check(test_order(5).given_up == 3, "sound: three lost frames are given up");
	sound_word(spoken, heard, 44, 1, 80, "sound: and the next word is heard whole");

	/* the voice mask of the profile's settings, which the game sets by its
	   table's second entry (voice_apply_player_voice_mask 0x53810): the words are heard at
	   half the pitch, about as loud, and at their own again without it */
	{
		static const XHV_VOICE_MASK anonymous = XHV_VOICE_MASK_ANONYMOUS, none = XHV_VOICE_MASK_NONE;
		int masked = 0, after = 0, masked_sound = 0;
		for (int turn = 0; turn < 2; turn++)
		{
			sound_settings(engine, spoken, heard);
			engine->UnregisterRemoteTalker(five);
			engine->RegisterRemoteTalker(five);
			check(SUCCEEDED(engine->SetVoiceMask(0, turn ? &none : &anonymous)), "sound: a voice mask is taken");
			run = sound_run(engine, five, 2200, 1700, 0, 0);
			sound_settings(engine, spoken, NULL);
			*(turn ? &after : &masked) = port_test_pitch(heard, 44);
			if (!turn)
				port_test_sound_size(heard, 44, &masked_sound);
		}
		check(after >= 85 && after <= 150 && masked >= after * 40 / 100 && masked <= after * 68 / 100,
			"sound: with the game's voice mask the word is heard at half the pitch it has without");
		check(masked_sound >= 800 * 8 && masked_sound <= 1400 * 8, "sound: and whole");
		printf("note: the voice mask: a voice heard at %d hertz is heard at %d with it\n", after, masked);
	}

	/* a full lobby: two say the same at the same time, then all fifteen.
	   Each has a decoder and a row of blocks of its own, so two are the
	   same wave twice as loud. Fifteen are more than a sample holds: it
	   stays at its limit and must not come out at the other end */
	{
		static const DWORD crowds[2] = { 1, 14 };
		for (int turn = 0; turn < 2; turn++)
		{
			sound_settings(engine, spoken, heard);
			engine->UnregisterRemoteTalker(five);
			engine->RegisterRemoteTalker(five);
			sound_crowd = crowds[turn];
			for (DWORD k = 0; k < sound_crowd; k++)
				engine->RegisterRemoteTalker(test_talker(k < 5 ? k : k + 1));
			run = sound_run(engine, five, 2200, 1700, 0, 0);
			sound_settings(engine, spoken, NULL);
			for (DWORD k = 0; k < sound_crowd; k++)
				engine->UnregisterRemoteTalker(test_talker(k < 5 ? k : k + 1));
			sound_crowd = 0;
			int later = -1, alike = 0, loud = 0;
			port_test_heard(spoken, heard, 44, 0, &later, &alike, &loud);
			printf("note: %lu say the same at once: %d ms later, %d of 100 alike, %d of 100 as loud\n", (unsigned long)crowds[turn] + 1, later,
				alike, loud);
			if (!turn)
				check(alike >= 80 && loud >= 150 && loud <= 250, "sound: two talkers at once are heard together, the wave the same and twice as loud");
			else
				check(alike >= 50 && loud >= 250, "sound: and so are fifteen, as loud as sound can be and not broken");
		}
	}

	/* the headset of who plays with the first gamepad, where the keyboard
	   is player one: controller 1 has both ends, and controller 0 none */
	port_test_setenv("PORT_ONLINE_HEADSET", "1");
	sound_settings(engine, spoken, heard);
	engine->UnregisterRemoteTalker(five);
	engine->RegisterRemoteTalker(five);
	engine->DoWork();
	check(test_headset(engine, 1) && !test_headset(engine, 0), "sound: with the second controller named, that one has the headset alone");
	DWORD first_port = test_voice.frames[0], second_port = test_voice.frames[1];
	run = sound_run(engine, five, 2200, 1700, 0, 0, 1);
	sound_settings(engine, spoken, NULL);
	check(run.given >= 35 && test_voice.frames[1] - second_port == run.given && test_voice.frames[0] == first_port,
		"sound: its microphone's frames are the second controller's");
	sound_word(spoken, heard, 44, 0, 80, "sound: and its earpiece plays the far talker");

	/* a talker that the game has off this headset, which the speakers play
	   or nobody here is to hear: the frames come and the earpiece is silent.
	   Off another port's headset alone it is heard */
	for (DWORD off_port = 0; off_port < 2; off_port++)
	{
		sound_settings(engine, spoken, heard);
		engine->UnregisterRemoteTalker(five);
		engine->RegisterRemoteTalker(five);
		port_voice_heard before = test_ear(5);
		check(port_voice_headset_on(5, 0) && port_voice_headset_on(5, 1) &&
			SUCCEEDED(engine->SetPlaybackPriority(five, off_port, (XHV_PLAYBACK_PRIORITY)-1)) && !port_voice_headset_on(5, (int)off_port) &&
			port_voice_headset_on(5, 1 - (int)off_port), "sound: a talker begins on every headset, and priority -1 turns it off one");
		run = sound_run(engine, five, 2200, 1700, 0, 0, 1);
		check(test_ear(5).frames - before.frames >= 35 && test_ear(5).off[off_port] - before.off[off_port] == test_ear(5).frames - before.frames &&
			test_ear(5).off[1 - off_port] == before.off[1 - off_port], "sound: its frames come, and are counted as off that one");
		sound_settings(engine, spoken, NULL);
		port_test_sound_size(heard, 44, &sounding);
		check(off_port ? sounding == 0 : sounding >= 800 * 8,
			off_port ? "sound: a talker off the earpiece's port is not heard there" : "sound: one off another port's headset is");
		SUCCEEDED(engine->SetPlaybackPriority(five, off_port, 0));
	}
	check(port_voice_headset_on(5, 0) && port_voice_headset_on(5, 1), "sound: and priority 0 turns it on again");
	port_test_setenv("PORT_ONLINE_HEADSET", NULL);

	/* voice mail with the sound headset */
	sound_settings(engine, spoken, heard);
	static BYTE message[0x499a];
	DWORD ready = test_voice.ready;
	check(SUCCEEDED(engine->VoiceMailRecord(0, 15000, sizeof(message), message)), "sound: a voice message records");
	port_voice_talk(0, 1);
	unsigned int start = port_net_milliseconds();
	while (port_net_milliseconds() - start < 1800)
	{
		engine->DoWork();
		port_test_sleep(16);
	}
	engine->VoiceMailStop(0);
	port_voice_talk(0, 0);
	check(test_voice.ready == ready + 1 && test_voice.mail_duration >= 900 && test_voice.mail_duration <= 1300,
		"sound: it holds the first word");
	sound_settings(engine, spoken, NULL);
	sound_settings(engine, spoken, heard);
	test_voice.mail_active[0] = SUCCEEDED(engine->VoiceMailPlay(0, test_voice.mail_size, message, FALSE));
	start = port_net_milliseconds();
	while (port_net_milliseconds() - start < 1800)
	{
		engine->DoWork();
		port_test_sleep(16);
	}
	sound_settings(engine, spoken, NULL);
	port_test_sound_size(heard, 44, &sounding);
	check(!test_voice.mail_active[0] && sounding >= 800 * 8 && sounding <= 1400 * 8, "sound: and plays on the earpiece");
	if (sounding < 800 * 8 || sounding > 1400 * 8)
		printf("note: %d samples of sound for %lu ms of message\n", sounding, (unsigned long)test_voice.mail_duration);

	/* a file that is not such a sound file: a silent microphone */
	sound_settings(engine, wrong, NULL);
	run = sound_run(engine, five, 1000, 1000, 0, 0);
	check(test_headset(engine, 0) && run.given == 0, "sound: a file at another rate is not spoken (it says so); the headset stays");

	/* the host's sound server: the test's stand-in for it */
	static const char stacks[] = "voice-stacks.txt";
	port_test_remove(stacks);
	port_test_setenv("PORT_TEST_SERVER_SPOKEN", spoken);
	port_test_setenv("PORT_TEST_SERVER_HEARD", played);
	port_test_setenv("PORT_TEST_SERVER_STACKS", stacks);
	sound_settings(engine, "pulse", "pulse");
	engine->UnregisterRemoteTalker(five);
	engine->RegisterRemoteTalker(five);
	run = sound_run(engine, five, 4200, 0, 0, 0);
	sound_settings(engine, NULL, NULL);
	port_test_setenv("PORT_TEST_SERVER_STACKS", NULL);
	check(run.given >= 85 && run.given <= 125, "sound: the server's microphone speaks without a push to talk, the words only");
	sound_word(spoken, played, 0, 0, 80, "sound: through the server the first word is heard");
	sound_word(spoken, played, 0, 1, 80, "sound: and the second one");
	/* the two threads the headset starts for the server (voice_sound.c)
	   ask the runtime for their alternate signal stack first of all
	   (port_host_fault_stack: 64 KB at least), and the stand-in's stream
	   calls, which run on them, wrote what each had at its first block;
	   on Windows the host layer's thread start keeps the room, and the
	   runtime's call says whether the program has it (-1) */
	unsigned long record_stack = 0, play_stack = 0;
	int stack_lines = port_test_thread_stacks(stacks, &record_stack, &play_stack);
	check(stack_lines == -1 || (stack_lines == 2 && record_stack >= 0x10000 && play_stack >= 0x10000),
		"sound: the microphone's thread and the earpiece's each have the runtime's stack for a fault's report "
		"(port_host_fault_stack)");
	if (stack_lines != -1)
		printf("note: the headset's threads' alternate signal stacks: %d lines, recording %lu bytes, playing %lu bytes\n",
			stack_lines, record_stack, play_stack);
	port_test_remove(stacks);

	/* no server */
	port_test_setenv("PORT_TEST_SERVER_SPOKEN", NULL);
	port_test_setenv("PORT_TEST_SERVER_HEARD", NULL);
	sound_settings(engine, "pulse", "pulse");
	run = sound_run(engine, five, 300, 300, 0, 0);
	check(test_headset(engine, 0) && run.given == 0, "sound: with no server the headset is silent (it says so)");
	sound_settings(engine, NULL, NULL);
	check(!test_headset(engine, 0), "sound: without the settings there is no headset again");
	engine->Release();
	port_test_remove(spoken);
	port_test_remove(heard);
	port_test_remove(wrong);
	port_test_remove(played);
}

/* the worse link (PORT_ONLINE_LAG, online_host.h): the same calls as
   datagrams(), with every datagram kept back, some overtaking others, or
   some dropped */
static void lag(void)
{
	XNetStartupParams parameters = test_parameters();
	unsigned short port_a = 0, port_b = 0;
	port_test_free_udp_port(&port_a);
	port_test_free_udp_port(&port_b);
	long a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP), b = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address to_a = test_ipv4(test_loopback, port_a), here_b = test_ipv4(test_loopback, port_b);
	check(bind(a, (const sockaddr *)&to_a, 0x10) == 0 && bind(b, (const sockaddr *)&here_b, 0x10) == 0, "lag: two datagram sockets");
	port_net_lag before, after;
	char buffer[64];

	/* a delay alone: nothing before it, everything in order after it */
	port_test_setenv("PORT_ONLINE_LAG", "60");
	XNetStartup(&parameters);
	port_net_lag_counts(&before);
	unsigned int sent = port_net_milliseconds();
	for (int i = 0; i < 5; i++)
	{
		buffer[0] = (char)i;
		sendto(b, buffer, 8 + i, 0, (const sockaddr *)&to_a, 0x10);
	}
	port_test_sleep(10);
	check(recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK, "lag: a datagram that came is not there before its delay (WSAEWOULDBLOCK)");
	bool waited = wait_readable(a, 2000);
	unsigned int took = port_net_milliseconds() - sent;
	check(waited && took >= 60 && took <= 160, "lag: select waits for the delay");
	bool order = true;
	for (int i = 0; i < 5; i++)
		order = recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 8 + i && buffer[0] == (char)i && order;
	port_net_lag_counts(&after);
	check(order && recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == -1, "lag: then all five come whole and in order");
	check(after.read - before.read == 5 && after.dropped == before.dropped && after.overtaken == before.overtaken, "lag: and are counted");

	/* jitter: some overtake, none is lost */
	port_test_setenv("PORT_ONLINE_LAG", "5,40");
	XNetStartup(&parameters);
	port_net_lag_counts(&before);
	int seen = 0, behind = 0, last = -1;
	unsigned int mask = 0;
	for (int i = 0; i < 30; i++)
	{
		buffer[0] = (char)i;
		sendto(b, buffer, 1, 0, (const sockaddr *)&to_a, 0x10);
	}
	for (int i = 0; i < 100 && seen < 30; i++)
	{
		port_test_sleep(2);
		while (recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 1)
		{
			behind += buffer[0] < last;
			last = buffer[0];
			mask |= 1u << buffer[0];
			seen++;
		}
	}
	port_net_lag_counts(&after);
	check(seen == 30 && mask == 0x3fffffff && after.dropped == before.dropped, "lag: with jitter every datagram comes, once");
	check(behind > 0 && after.overtaken > before.overtaken, "lag: and some overtake earlier ones");

	/* loss: about the part asked for; a closed socket keeps nothing */
	port_test_setenv("PORT_ONLINE_LAG", "0,0,300");
	XNetStartup(&parameters);
	port_net_lag_counts(&before);
	seen = 0;
	for (int i = 0; i < 1000; i++)
	{
		sendto(b, buffer, 1, 0, (const sockaddr *)&to_a, 0x10);
		while (recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 1)
			seen++;
	}
	port_net_lag_counts(&after);
	check(after.read - before.read == 1000 && seen == (int)(1000 - (after.dropped - before.dropped)) && seen > 600 && seen < 800,
		"lag: 300 in a thousand are dropped, the rest come");
	port_test_setenv("PORT_ONLINE_LAG", "20");
	XNetStartup(&parameters);
	sendto(b, buffer, 1, 0, (const sockaddr *)&to_a, 0x10);
	recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL);
	closesocket(a);
	a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	check(bind(a, (const sockaddr *)&to_a, 0x10) == 0 && !wait_readable(a, 60), "lag: what a closed socket had kept is gone");

	/* the most it keeps: the rest waits in the host's buffer */
	port_test_setenv("PORT_ONLINE_LAG", "9000");
	XNetStartup(&parameters);
	port_net_lag_counts(&before);
	for (int i = 0; i < 5000; i++)
	{
		sendto(b, buffer, 1, 0, (const sockaddr *)&to_a, 0x10);
		if (i % 50 == 49)
			wait_readable(a, 0);
	}
	port_net_lag_counts(&after);
	check(after.read - before.read == 4096 && recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK,
		"lag: of 5,000 datagrams it keeps 4,096 (WSAEWOULDBLOCK until one is due)");
	closesocket(a);
	a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	check(bind(a, (const sockaddr *)&to_a, 0x10) == 0, "lag: the socket closed and made anew");
	port_test_setenv("PORT_ONLINE_LAG", "20");
	XNetStartup(&parameters);
	sendto(b, buffer, 5, 0, (const sockaddr *)&to_a, 0x10);
	check(wait_readable(a, 2000) && recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 5, "lag: and it keeps datagrams again");

	/* a setting that does not read whole, and none */
	static const char *const bad[4] = { "a", "20,", "20,10,2000", "1,2,3,4" };
	bool plain = true;
	for (int i = 0; i < 5; i++)
	{
		port_test_setenv("PORT_ONLINE_LAG", i < 4 ? bad[i] : NULL);
		XNetStartup(&parameters);
		port_net_lag_counts(&before);
		sendto(b, buffer, 3, 0, (const sockaddr *)&to_a, 0x10);
		plain = wait_readable(a, 2000) && recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 3 && plain;
		port_net_lag_counts(&after);
		plain = after.read == before.read && plain;
	}
	check(plain, "lag: without the setting, or with one that does not read, the link is the host's own");
	closesocket(a);
	closesocket(b);
}

static void link_down(void)
{
	XNADDR address;
	port_test_setenv("PORT_ONLINE_ADDRESS", "off");
	XNetStartupParams parameters = test_parameters();
	XNetStartup(&parameters);
	check(XNetGetEthernetLinkStatus() == 0, "PORT_ONLINE_ADDRESS=off: the link is down (the game stays offline)");
	memset(&address, 0xff, sizeof(address));
	check(XNetGetTitleXnAddr(&address) == XNET_GET_XNADDR_NONE && all_zero(&address, sizeof(address)), "and there is no title address");
	port_test_setenv("PORT_ONLINE_ADDRESS", NULL);
	XNetStartup(&parameters);
	bool up = (XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE) != 0;
	DWORD flags = XNetGetTitleXnAddr(&address);
	check(up == (flags != XNET_GET_XNADDR_NONE), "from the host's interfaces: the link is up exactly when there is a title address");
	printf("note: the host %s a running interface other than the loopback one\n", up ? "has" : "has no");
}

/* a run of build_test.py's with the stand-in's PORT_TEST_SERVER_OVERFLOW:
   the headset on the server, whose recording or playing
   stream runs its thread's stack out at its first block. The runtime's
   report and the fault's own end of the process are what the script
   looks for; a run that comes back from here failed */
static void voice_overflow(void)
{
	static const char spoken[] = "voice-overflow-spoken.wav", played[] = "voice-overflow-played.raw";
	XUID five = test_talker(5);
	port_test_speech(spoken, 8000);
	port_test_setenv("PORT_TEST_SERVER_SPOKEN", spoken);
	port_test_setenv("PORT_TEST_SERVER_HEARD", played);
	sound_settings(NULL, "pulse", "pulse");
	XHVEngine *engine = test_voice_create(15);
	if (engine)
	{
		engine->RegisterRemoteTalker(five);
		sound_run(engine, five, 3000, 0, 0, 0);
		sound_settings(engine, NULL, NULL);
		engine->Release();
	}
	port_test_remove(spoken);
	port_test_remove(played);
	printf("the stack overflow did not end the run%s\n", engine ? "" : " (no voice engine)");
}

int __cdecl main(void)
{
	test_second second;
	if (port_test_overflow_run())
	{
		port_test_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
		port_test_setenv("PORT_ONLINE_PORT_BASE", "0");
		startup();
		voice_overflow();
		return 2;
	}
	if (port_test_is_second(&second, sizeof(second)))
	{
		/* the client's process, on a host that starts the program again
		   for it: the start-up the first process had done, then its part
		   (the settings came with the environment) */
		who = "(client) ";
		startup();
		client(&second.host, &second.kid, &second.key, second.base);
	}
	port_test_setenv("PORT_ONLINE_ADDRESS", "127.0.0.1");
	port_test_setenv("PORT_ONLINE_PORT_BASE", "0");
	startup();
	accounts();
	datagrams();
	streams();
	keys();
	connections();
	addresses();
	qos();
	peers();
	last_word();
	outsiders();
	probes_lost();
	broadcasts();
	voice();
	voice_sound();
	lag();
	link_down();
	check(XOnlineCleanup() == S_OK && WSACleanup() == 0 && XNetCleanup() == 0, "the three clean-up calls (transport_shutdown 0x8d970)");
	printf("%d of %d checks pass\n", checks - failures, checks);
	return failures != 0;
}

#endif
