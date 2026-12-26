/* port: checks the native families (online_native.h) on the loopback
   interface, calling it the way the game's callers do: start-up as
   transport_start_network_libraries 0x8d840 makes it, the transport's datagram
   endpoints (UDP and the voice-and-data kind), a TCP connection made without
   blocking and watched with select as transport_endpoint_test_connection
   0xb52b0 watches it, the reasons WSAGetLastError gives, the key, address and
   connection calls, a peer's datagrams between two processes (a session's host
   and a client joining it, each with its own port base) with the host finding
   the client's console address and key as transport_security_resolve_address
   0x7ab60 does, quality-of-service probes (in one process and between the two)
   read as network_qos.cpp reads them, what a stranger on the network can send
   (made-up senders, answers to probes nobody asked it, more than the game can
   read: outsiders), probes on a network that loses datagrams, the link going
   down, and the voice engine driven as network_voice.cpp drives it, with the
   scripted headset at both ends of one process. Built as a game file is built,
   so every call goes through the decorated name a game object uses;
   online_native_test_host.c plays the far end of the TCP connection and sets
   the port's settings. build_test.py --native builds, links and runs it; it
   prints one line per failed check and exits nonzero on any. */

#ifdef PORT_ONLINE_NATIVE

#include "xhv.h"   /* xonline.h comes with it */
#include "online_bytes.h"
#include "online_host.h"   /* the headset's push to talk and what was heard */
#include "test_checks.h"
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

/* 0x17 is the console's IPv6, with addresses of 0x1c bytes; only where the host
   has the loopback address */
static void datagrams_on_ipv6(void)
{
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
	check(sendto(v6, "over six", 5, 0, (const sockaddr *)&six, 0x1c) == 5 && wait_readable(v6b, 2000), "IPv6 sendto");
	char buffer[64];
	union { char bytes[0x1c]; test_socket_address address; } from;
	memset(&from, 0, sizeof(from));
	int from_length = sizeof(from);
	check(recvfrom(v6b, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == 5 &&
		from_length == 0x1c && from.address.family == 0x17 && from.address.ipv6_address[7] == htons(1),
		"IPv6 recvfrom: 0x1c bytes, family 0x17");
	from_length = 0x10;
	check(sendto(v6, "over six", 5, 0, (const sockaddr *)&six, 0x1c) == 5 && wait_readable(v6b, 2000) &&
		recvfrom(v6b, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 && other_reason(),
		"IPv6 sender in a 0x10-byte buffer fails");
	closesocket(v6b);
	closesocket(v6);
}

static const char test_words[] = "system link";      /* 11 bytes */

/* a read with nothing to read: "try again", with either call */
static bool nothing_there(long s)
{
	char buffer[64];
	return recvfrom(s, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK &&
		recv(s, buffer, sizeof(buffer), 0) == -1 && WSAGetLastError() == WSAEWOULDBLOCK;
}

/* the options that the game sets and reads, and those it does not */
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

/* From socket b, bound to the loopback address and port_b, to a: read into a
   room of so many bytes, with the sender as the console writes it. What is
   longer than the room is cut off, on every host (online_host.h) */
static void datagram_read(long a, long b, unsigned short port_b, const test_socket_address *to_a, int room, const char *what)
{
	char buffer[64];
	union { char bytes[0x1c]; test_socket_address address; } from;
	int from_length = sizeof(from);
	check(sendto(b, test_words, 11, 0, (const sockaddr *)to_a, 0x10) == 11, "sendto: all 11 bytes");
	check(wait_readable(a, 2000), "select: the datagram is there");
	memset(buffer, 0, sizeof(buffer));
	memset(&from, 0xcc, sizeof(from));
	int read = recvfrom(a, buffer, room, 0, (sockaddr *)&from, &from_length);
	check(read == (room < 11 ? room : 11) && memcmp(buffer, test_words, read) == 0 && buffer[read] == 0, what);
	check(from_length == 0x10 && from.address.family == AF_INET && from.address.port == htons(port_b) &&
		from.address.ipv4_address == htonl(test_loopback), "recvfrom: the sender, as the console writes it");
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
	check(sendto(a, test_words, 6, 0, (const sockaddr *)&to_nobody, 0x10) == 6, "sendto a port nobody holds: sent");
	port_test_sleep(50);
	check(nothing_there(a), "the next read finds nothing, and fails no other way");
	char buffer[64];
	check(sendto(b, test_words, 11, 0, (const sockaddr *)&to_a, 0x10) == 11 && wait_readable(a, 2000) &&
		recvfrom(a, buffer, sizeof(buffer), 0, NULL, NULL) == 11, "and the next datagram arrives");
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
	check(bind(a, (const sockaddr *)&any, 0x10) == 0, "bind to any address");
	check(bind(b, (const sockaddr *)&to_b, 0x10) == 0, "bind to the loopback address");

	/* transport_endpoint_receive_from 0xb5060: nothing there yet is "try again" (-2) */
	check(nothing_there(a), "recvfrom with nothing there: WSAEWOULDBLOCK");
	/* transport_endpoint_send_to 0xb5110 sends; transport_endpoint_receive_from reads and keeps the sender */
	datagram_read(a, b, port_b, &to_a, 64, "recvfrom: the datagram");
	datagram_read(a, b, port_b, &to_a, 4, "recvfrom of 11 bytes into a room of 4: the first 4, and no more written");

	/* the other way, from the socket bound to any address */
	char buffer[64];
	check(sendto(a, test_words, 6, 0, (const sockaddr *)&to_b, 0x10) == 6 && wait_readable(b, 2000) &&
		recvfrom(b, buffer, sizeof(buffer), 0, NULL, NULL) == 6, "sendto and recvfrom with no sender asked for");
	datagram_to_nobody(a, b, port_a, port_b);

	check(sendto(b, test_words, 4, 1, (const sockaddr *)&to_a, 0x10) == -1 && other_reason(), "flags other than 0 are not taken");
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

	/* the far end goes away: transport_endpoint_receive 0xb4fa0 reads 0, and
	   writing fails without stopping the program */
	s = nonblocking_socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	result = connect(s, (const sockaddr *)&to, 0x10);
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
	   one does not, and is not "connected" to
	   network_observer_answer_connect_request */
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

/* the console address the port gives a machine (online_machines.cpp,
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

/* transport_address_to_secure_xnet_ip 0x7aec0's test of a secure address, as
   the game holds it (byte-swapped): not 0 (transport_address_is_set), and its
   low byte, once swapped back, 0 */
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
   online_logon_add_user 0x6c8b0 starts it and online_logon_task_update 0x6c2a0
   drives it */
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

/* what the probes' checks share: a session's key, listened under; a key that is
   not; and a lookup's two targets, this machine under each */
static struct
{
	XNKID kid, stranger;
	XNKEY key;
	XNADDR own;
	const XNADDR *addresses[2];
	const XNKID *kids[2];
	const XNKEY *keys[2];
} qos_test;

static void qos_start(void)
{
	/* the QoS port is the game's 1002 plus the base, so not base 0 */
	unsigned base = 0;
	check(port_test_free_base(&base) == 0, "QoS: a base with game ports 1000 and 1002 free");
	/* The last start had port 1002 itself where a program may take it (as
	   root, or in the emulator), and a second start keeps that socket even
	   when the base changes. */
	XNetCleanup();
	set_base(base);
	check(XNetCreateKey(&qos_test.kid, &qos_test.key) == 0 && XNetRegisterKey(&qos_test.kid, &qos_test.key) == 0, "QoS: a session's key");
	memset(&qos_test.stranger, 0x5a, sizeof(qos_test.stranger));
	XNetGetTitleXnAddr(&qos_test.own);
	qos_test.addresses[0] = qos_test.addresses[1] = &qos_test.own;
	qos_test.kids[0] = &qos_test.kid;
	qos_test.kids[1] = &qos_test.stranger;
	qos_test.keys[0] = qos_test.keys[1] = &qos_test.key;
}

/* network_session_set_key 0x5fb00, then session_listing_update_probe_reply 0x731d0 */
static void qos_listen(void)
{
	check(XNetQosListen(&qos_test.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0, "listen under the key (1)");
	check(XNetQosListen(&qos_test.kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0, "the data to answer with (5)");
	check(XNetQosListen(&qos_test.kid, NULL, 0, 20000, 9) == 0, "the rate (9)");
	static BYTE big[0x3fd];
	check(XNetQosListen(&qos_test.kid, big, 0x3fc, 0, 5) == 0 && XNetQosListen(&qos_test.kid, big, sizeof(big), 0, 5) != 0,
		"0x3fc bytes of data (cfgQosDataLimitDiv4 0xff), not 0x3fd");
	check(XNetQosListen(&qos_test.kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0, "the data again");
	check(XNetQosListen(&qos_test.stranger, big, sizeof(big), 0, 5) != 0, "a new listener refuses too much data");
	check(XNetQosListen(&qos_test.stranger, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) != 0, "no listener to stop for a key not listened under");
}

/* network_observer_channel_probe 0x77480: 8 probes, 16384 bits a
   second (qos_lookup's rate for NONE); one target answers, one (a key
   not listened under) does not and completes when its time is up */
static XNQOS *qos_two_targets(void)
{
	XNQOS *probe = NULL;
	unsigned asked = port_net_milliseconds();
	check(XNetQosLookup(2, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && probe &&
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
	return probe;
}

/* session_state_joining_update_lookup 0x6f4b0: no probes, only the data */
static XNQOS *qos_data_only(void)
{
	XNQOS *data_only = NULL;
	check(XNetQosLookup(1, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 0, 4096, 0, 0, &data_only) == 0 && qos_wait(data_only, 3000) &&
		qos_status(data_only, 0) == 5 && data_only->axnqosinfo[0].cbData == sizeof(test_description),
		"a lookup with no probes: the data");
	return data_only;
}

/* the online service's probe (qos_service_lookup 0x7b5e0, which
   online_logon_update_qos_probe 0x2bb04e starts while a sign-in task's
   status is 1): no service, so a result complete at once, its one target
   not contacted; the game counts it as done, takes no measurement from it
   and releases it (online_logon_finish_qos_probe 0x2bb0e9), so it does not
   start a new probe the next frame */
static void qos_of_the_service(void)
{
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
}

/* the tables' ends: 8 listeners, one a key; 32 lookups at once, the
   game's own pool of handles (qos_attempts_initialize 0x7b3e0); 64 targets a
   lookup. One past each is refused, and room given back is used again */
static void qos_most_listeners(void)
{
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
}

static void qos_most_lookups(void)
{
	static XNQOS *lookups[33];
	bool all = true;
	const XNKID *nobody[1] = { &qos_test.stranger };
	for (int i = 0; i < 32; i++)
		all = XNetQosLookup(1, qos_test.addresses, nobody, qos_test.keys, 0, 0, 0, 1, 16384, 0, 0, &lookups[i]) == 0 && lookups[i] && all;
	check(all, "32 lookups at once");
	check(XNetQosLookup(1, qos_test.addresses, nobody, qos_test.keys, 0, 0, 0, 1, 16384, 0, 0, &lookups[32]) != 0 && !lookups[32],
		"a 33rd is refused, with no result");
	check(XNetQosRelease(lookups[5]) == 0 &&
		XNetQosLookup(1, qos_test.addresses, nobody, qos_test.keys, 0, 0, 0, 1, 16384, 0, 0, &lookups[5]) == 0, "one released, and the next has room");
	all = true;
	for (int i = 0; i < 32; i++)
		all = XNetQosRelease(lookups[i]) == 0 && all;
	check(all, "every lookup released");
}

static void qos_most_targets(void)
{
	static const XNADDR *many_addresses[65];
	static const XNKID *many_kids[65];
	static const XNKEY *many_keys[65];
	for (int i = 0; i < 65; i++)
	{
		many_addresses[i] = &qos_test.own;
		many_kids[i] = &qos_test.stranger;
		many_keys[i] = &qos_test.key;
	}
	XNQOS *many = NULL;
	check(XNetQosLookup(65, many_addresses, many_kids, many_keys, 0, 0, 0, 1, 16384, 0, 0, &many) != 0 && !many,
		"65 targets in a lookup are refused");
	check(XNetQosLookup(64, many_addresses, many_kids, many_keys, 0, 0, 0, 20, 16384, 0, 0, &many) == 0 && many &&
		many->cxnqos == 64 && qos_wait(many, 4000) && many->axnqosinfo[63].cProbesXmit == 16,
		"64 are not; of 20 probes to each, 16 are sent");
	check(XNetQosRelease(many) == 0, "and the lookup is released");
}

static void qos(void)
{
	qos_start();
	qos_listen();
	XNQOS *probe = qos_two_targets(), *data_only = qos_data_only();

	/* network_session_release_key 0x5fb60 */
	check(XNetQosListen(&qos_test.kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE) == 0, "listening stops (0x10)");
	check(XNetQosRelease(probe) == 0 && XNetQosRelease(data_only) == 0, "XNetQosRelease: 0 (qos_release forgets them)");
	check(XNetQosRelease(probe) != 0, "a result released twice: 1");
	qos_of_the_service();
	qos_most_listeners();
	qos_most_lookups();
	qos_most_targets();

	/* clean-up completes what is pending */
	XNQOS *pending = NULL;
	check(XNetQosLookup(1, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 8, 16384, 0, 0, &pending) == 0 && pending &&
		pending->cxnqosPending == 1, "a lookup nobody answers now");
	check(XNetCleanup() == 0 && pending && pending->cxnqosPending == 0 && qos_status(pending, 0) == 3,
		"XNetCleanup completes it, not contacted");
	check(XNetQosRelease(pending) == 0, "and it is released after");
	set_base(0);
}

/* another program has the probe port when a session begins to listen
   (network_session_set_key 0x5fb00 does not read whether it could): the key
   is listened under all the same, and answered once the port is free */
static void qos_port_taken(void)
{
	qos_start();
	XNetCleanup();
	long other = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	test_socket_address probe_port = test_ipv4(0, 1002);
	check(other != -1 && bind(other, (const sockaddr *)&probe_port, 0x10) == 0, "another socket has the probe port");
	XNetStartupParams parameters = test_parameters();
	XNetStartup(&parameters);
	check(XNetRegisterKey(&qos_test.kid, &qos_test.key) == 0 &&
		XNetQosListen(&qos_test.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		XNetQosListen(&qos_test.kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0,
		"a session's key is listened under all the same");
	closesocket(other);
	XNetGetEthernetLinkStatus();           /* a frame, in which the port is asked for again */
	XNQOS *probe = NULL;
	check(XNetQosLookup(1, qos_test.addresses, qos_test.kids, qos_test.keys, 0, 0, 0, 8, 16384, 0, 0, &probe) == 0 && qos_wait(probe, 4000) &&
		probe->axnqosinfo[0].cProbesRecv == 8 && probe->axnqosinfo[0].cbData == sizeof(test_description),
		"and answers all 8 probes, with its data, once the port is free");
	XNetQosRelease(probe);
	XNetCleanup();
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

/* with the host's port 1000 bound: ports that another socket holds */
static void ports_are_taken(void)
{
	test_socket_address any = test_ipv4(0, 1000);
	/* a port another socket holds: the bind fails with the host's own
	   reason, which transport_endpoint_open_at_local_address 0xb4ed0 reads and
	   drops, and the port prints one error line for it */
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
}

/* a datagram without the port's header is not the port's */
static void stray_datagram(long s, unsigned short host_port)
{
	char buffer[32];
	test_socket_address from;
	int from_length = 0x10;
	check(port_test_send_raw(host_port, "stray", 5) == 0, "a datagram that is not the port's");
	bool dropped = wait_readable(s, 2000);
	dropped = dropped && recvfrom(s, buffer, sizeof(buffer), 0, (sockaddr *)&from, &from_length) == -1 &&
		WSAGetLastError() == WSAEWOULDBLOCK;
	check(dropped, "it is dropped: WSAEWOULDBLOCK");
}

/* the client's join, and the answer to it */
static void client_joins(long s, const XNKID *kid, unsigned client_base)
{
	char buffer[32];
	BYTE random[16];
	test_socket_address from;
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
	check(memcmp(&remote_kid, kid, sizeof(*kid)) == 0, "and the session's key (in the game's registry)");
	check(XNetGetConnectStatus(in) == 2 && XNetConnect(in) == 0, "connected: network_observer_answer_connect_request lets the request through");
	check(sendto(s, "welcome", 7, 0, (const sockaddr *)&from, 0x10) == 7, "the answer, to the client's secure address");
}

/* the host goes on with its frames (answering the client's probes) until the
   client is done: its exit status */
static int serve_until_done(int child)
{
	int status = child > 0 ? -2 : -1;
	for (int waited = 0; status == -2 && waited < 15000; waited += 10)
	{
		XNetGetEthernetLinkStatus();
		status = port_test_wait_child(child, 10);
	}
	return status == -2 ? port_test_wait_child(child, -1) : status;
}

static void peers(void)
{
	/* each process's game ports 1000 and 1002 land on free host ports */
	unsigned host_base = 0, client_base = 0;
	check(port_test_free_base(&host_base) == 0 && port_test_free_base(&client_base) == 0 &&
		host_base != client_base && (host_base > client_base ? host_base - client_base : client_base - host_base) > 2,
		"two bases with free ports");
	/* Release the preceding check's port before starting the host. */
	XNetCleanup();
	set_base(host_base);
	test_second second;
	memset(&second, 0, sizeof(second));
	second.base = client_base;
	XNetGetTitleXnAddr(&second.host);
	check(XNetCreateKey(&second.kid, &second.key) == 0 && XNetRegisterKey(&second.kid, &second.key) == 0, "the host's session key");
	check(XNetQosListen(&second.kid, NULL, 0, 0, XNET_QOS_LISTEN_ENABLE) == 0 &&
		XNetQosListen(&second.kid, (const BYTE *)test_description, sizeof(test_description), 0, 5) == 0,
		"the host listens for QoS probes, with its session's data");
	long s = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_VDP);
	test_socket_address any = test_ipv4(0, 1000);
	check(s != -1 && bind(s, (const sockaddr *)&any, 0x10) == 0, "the host's port 1000");

	ports_are_taken();
	stray_datagram(s, (unsigned short)(host_base + 1000u));

	/* some drawn before there are two processes, as in a program that ran
	   for a while */
	BYTE random[16];
	check(XNetRandom(random, sizeof(random)) == 0 && !all_zero(random, sizeof(random)), "16 random bytes");
	int child = port_test_second(&second, sizeof(second));
	if (child == 0)
	{
		closesocket(s);
		client(&second.host, &second.kid, &second.key, client_base);
	}
	check(child > 0, "the client's process");
	client_joins(s, &second.kid, client_base);
	check(serve_until_done(child) == 0, "every check in the client passes");
	XNetQosListen(&second.kid, NULL, 0, 0, XNET_QOS_LISTEN_RELEASE);
	closesocket(s);
	XNetUnregisterKey(&second.kid);
	set_base(0);
}

#include "online_native_test_strangers.h"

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

/* Whoever knew the number of a copy's next search could send one with it
   first, and the copy's own would be dropped as one that came before */
static void numbers_tell_nothing(long s, long reader)
{
	const test_socket_address everyone = test_ipv4(0xffffffffUL, 1001);
	DWORD last = 0;
	bool told = false;
	int count = 0;
	for (; count < 16; count++)
	{
		port_net_frame frame;
		port_net_address from;
		char buffer[8];
		sendto(s, "x", 1, 0, (const sockaddr *)&everyone, 0x10);
		if (!wait_readable(reader, 2000) || port_net_receive_frame((int)reader, &frame, buffer, sizeof(buffer), &from) != 1 || !frame.again)
			break;
		DWORD number = port_read_le32(frame.number);
		told = told || (count && number - last + 256 < 512);
		last = number;
	}
	check(count == 16 && !told, "broadcasts: the number of one says nothing of the next one's");
}

/* The system link broadcasts: system_link_search_update 0xb2ea0 sends its session
   query, and network_message_answer_search 0x93fa0 the answer, to
   255.255.255.255 on the game's port 1001. Natively a broadcast goes to the
   host's broadcast address for the port's network (127.255.255.255 for
   127.0.0.1), at this copy's base and each base PORT_ONLINE_LINK_BASES names.
   Three copies' endpoints in one process: this one's, a listed copy's and an
   unlisted one's. (system_link_test.py runs the game's own query and answer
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
	numbers_tell_nothing(s_own, s_listed);
	read_out(s_own);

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

#include "online_native_test_voice.h"

#include "online_native_test_sound.h"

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

/* a delay alone: nothing before it, everything in order after it */
static void lag_delay(void)
{
	port_net_lag before, after;
	char buffer[64];
	lag_of("60");
	port_net_lag_counts(&before);
	unsigned int sent = port_net_milliseconds();
	for (int i = 0; i < 5; i++)
	{
		buffer[0] = (char)i;
		sendto(lag_test.b, buffer, 8 + i, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	}
	port_test_sleep(10);
	check(recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == -1 && WSAGetLastError() == WSAEWOULDBLOCK, "lag: a datagram that came is not there before its delay (WSAEWOULDBLOCK)");
	bool waited = wait_readable(lag_test.a, 2000);
	unsigned int took = port_net_milliseconds() - sent;
	check(waited && took >= 60 && took <= 160, "lag: select waits for the delay");
	bool order = true;
	for (int i = 0; i < 5; i++)
		order = recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 8 + i && buffer[0] == (char)i && order;
	port_net_lag_counts(&after);
	check(order && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == -1, "lag: then all five come whole and in order");
	check(after.read - before.read == 5 && after.dropped == before.dropped && after.overtaken == before.overtaken, "lag: and are counted");
}

/* jitter: some overtake, none is lost */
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
	check(behind > 0 && after.overtaken > before.overtaken, "lag: and some overtake earlier ones");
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
	closesocket(lag_test.a);
	lag_test.a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	check(bind(lag_test.a, (const sockaddr *)&lag_test.to_a, 0x10) == 0 && !wait_readable(lag_test.a, 60), "lag: what a closed socket had kept is gone");
}

/* the most it keeps: the rest waits in the host's buffer */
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
	closesocket(lag_test.a);
	lag_test.a = nonblocking_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	check(bind(lag_test.a, (const sockaddr *)&lag_test.to_a, 0x10) == 0, "lag: the socket closed and made anew");
	lag_of("20");
	sendto(lag_test.b, buffer, 5, 0, (const sockaddr *)&lag_test.to_a, 0x10);
	check(wait_readable(lag_test.a, 2000) && recvfrom(lag_test.a, buffer, sizeof(buffer), 0, NULL, NULL) == 5, "lag: and it keeps datagrams again");
}

/* a setting that does not read whole, and none */
static void lag_not_set(void)
{
	port_net_lag before, after;
	char buffer[64];
	static const char *const bad[4] = { "a", "20,", "20,10,2000", "1,2,3,4" };
	bool plain = true;
	for (int i = 0; i < 5; i++)
	{
		lag_of(i < 4 ? bad[i] : NULL);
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
	sound_settings(NULL, "host", "host");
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
	qos_port_taken();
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
