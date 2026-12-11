/* port: native networking for the families done so far: the socket calls,
   the secure network layer's keys, and its connections. The game side of
   the port's own networking: built as a game file is built, so each
   definition has the declaration and decorated name the game's objects
   use (port/platform/xtl_net.h); the host's sockets are reached through
   online_host.h, carried out by online_host.c.

   Built only when PORT_ONLINE_NATIVE is defined. online_offline.cpp then
   leaves these families out and still answers every other call the offline
   way. In particular the link is still reported down, so the game never
   starts its transport and none of this is reached in play: the port
   starts offline until the start-up, address and online service families
   are native too. The test (online_native_test.cpp) drives these calls the
   way the game's callers do, on the loopback interface.

   The secure layer natively: the game registers a key for each session
   (transport_security_create_key 0x7a8a0, transport_security_register_key
   0x7a920), turns a peer's console address and key into the address it
   sends to (transport_security_get_address 0x7adf0), and asks for a
   connection to that address before using it (function_07acc0 0x7acc0).
   The port has no secure layer of its own: a peer's address is its host
   address, so a connection needs nothing set up. Keys are kept in a
   registry only so that registering and releasing them answers as the
   callers expect, and every address counts as connected. */

#ifdef PORT_ONLINE_NATIVE

#include "xtl_net.h"
#include "online_host.h"
#include <string.h>

namespace
{

/* The console's socket addresses, as the game builds them
   (transport_address_to_socket_address 0xb5470) and reads them
   (socket_address_to_transport_address 0xb5560): a 2-byte family, the port
   in network order at +2, then for IPv4 the address at +4 (0x10 bytes in
   all), and for IPv6 a dword at +4, the address at +8 and a dword at +0x18
   (0x1c bytes). The game writes AF_INET for IPv4 and 0x17 for IPv6, and
   never fills IPv6's two dwords, so they go to the host as zero. */
const int port_console_ipv6 = 0x17;
const int port_console_ipv4_size = 0x10;
const int port_console_ipv6_size = 0x1c;

bool port_address_in(const struct sockaddr *address, int length, port_net_address *plain)
{
	const BYTE *bytes = (const BYTE *)address;
	memset(plain, 0, sizeof(*plain));
	if (!bytes)
		return false;
	int family = bytes[0] | (bytes[1] << 8);
	if (family == AF_INET && length >= port_console_ipv4_size)
	{
		plain->family = PORT_NET_FAMILY_IPV4;
		memcpy(plain->port, bytes + 2, 2);
		memcpy(plain->address, bytes + 4, 4);
		return true;
	}
	if (family == port_console_ipv6 && length >= port_console_ipv6_size)
	{
		plain->family = PORT_NET_FAMILY_IPV6;
		memcpy(plain->port, bytes + 2, 2);
		memcpy(plain->address, bytes + 8, 16);
		return true;
	}
	return false;
}

/* the console's form of an address the host gave, in room bytes; its
   size, or 0 when it does not fit */
int port_address_out(const port_net_address *plain, struct sockaddr *address, int room)
{
	BYTE *bytes = (BYTE *)address;
	if (plain->family == PORT_NET_FAMILY_IPV4 && room >= port_console_ipv4_size)
	{
		memset(bytes, 0, port_console_ipv4_size);
		bytes[0] = AF_INET;
		memcpy(bytes + 2, plain->port, 2);
		memcpy(bytes + 4, plain->address, 4);
		return port_console_ipv4_size;
	}
	if (plain->family == PORT_NET_FAMILY_IPV6 && room >= port_console_ipv6_size)
	{
		memset(bytes, 0, port_console_ipv6_size);
		bytes[0] = (BYTE)port_console_ipv6;
		memcpy(bytes + 2, plain->port, 2);
		memcpy(bytes + 4, &plain->flow, 4);
		memcpy(bytes + 8, plain->address, 16);
		memcpy(bytes + 0x18, &plain->scope, 4);
		return port_console_ipv6_size;
	}
	return 0;
}

/* the socket options the game names (transport_endpoint_option_name
   0xb4da0), always at SOL_SOCKET and as one 4-byte number; 0 for the two
   the host is not asked for: SO_LINGER, which no caller sets or reads, and
   0x4001, which has no host counterpart and whose one caller
   (function_b51b0 0xb51b0) ignores the result */
int port_option(int level, int name)
{
	if (level != SOL_SOCKET)
		return 0;
	switch (name)
	{
	case SO_REUSEADDR: return PORT_NET_OPTION_REUSE_ADDRESS;
	case SO_BROADCAST: return PORT_NET_OPTION_BROADCAST;
	case SO_SNDBUF: return PORT_NET_OPTION_SEND_BUFFER;
	case SO_RCVBUF: return PORT_NET_OPTION_RECEIVE_BUFFER;
	default: return 0;
	}
}

/* The key registry. function_8d840 0x8d840 asks the console's library for
   8 keys (cfgKeyRegMax), and the game's own registry (g_4cf7d4) has 8
   entries, each released (XNetUnregisterKey) before it is reused or
   cleared. Two of the game's entries may hold the same key identifier
   (a session's and a helper's), so a key is counted: it stays until each
   registration of it is released. The keys themselves are not used:
   the port sends to a peer's host address as it is. All callers run on
   the game's main loop. */
const int port_key_capacity = 8;

struct port_key
{
	DWORD uses;
	XNKID kid;
	XNKEY key;
};

port_key port_keys[port_key_capacity];

port_key *port_find_key(const XNKID *kid)
{
	for (int i = 0; i < port_key_capacity; i++)
		if (port_keys[i].uses && memcmp(&port_keys[i].kid, kid, sizeof(*kid)) == 0)
			return &port_keys[i];
	return NULL;
}

/* the state that lets a peer's request through (function_0785d0 0x785d0;
   function_07acf0 0x7acf0 hands the game 0 to 3 as they come) */
const DWORD port_connected = 2;

}

/* ---- sockets ------------------------------------------------------------
   The callers (unknown_0b4da0.cpp, transport.cpp, include/unknown_0b4da0.h):
   - function_8d840 0x8d840 starts the sockets with WSAStartup(2.0) and
     goes on only on 0; it reads nothing back.
   - function_b53e0 0xb53e0 asks for three kinds: datagrams over UDP,
     datagrams over the console's voice-and-data protocol (plain UDP here),
     and TCP streams, for IPv4 (AF_INET) or IPv6 (0x17); it keeps -1 as
     "no socket".
   - Every call fails with -1 (send and receive calls too) and the reason
     comes from WSAGetLastError: WSAEWOULDBLOCK means try again
     (function_b4fa0, function_b5060: -2), and also a connection still
     being made (function_b51b0 then waits for it); WSAEHOSTUNREACH means
     no route (function_b5000, function_b5110: -1); anything else is -3.
     The other reasons are the host's own error numbers, which can equal
     neither.
   - transport_endpoint_set_nonblocking (include/unknown_0b4da0.h) passes
     FIONBIO and 1; network_link_open_endpoint 0x92ae0 needs SO_BROADCAST
     to be set; function_b53e0 reads SO_RCVBUF and only tests it for 0.
   - The flags of every send and receive are 0, and shutdown's argument is
     2 (both directions); nothing else is asked, so nothing else is taken.
   - transport_endpoint_test_connection 0xb52b0 looks without waiting
     (a time limit of {0, 0}) at one socket in the write and error sets: in
     the error set the connection failed, in the write set it is made. */

int __stdcall WSAStartup(WORD version, WSADATA *data)
{
	(void)version;
	if (data)
		memset(data, 0, sizeof(*data));
	return 0;
}

int __stdcall WSACleanup(void) { return 0; }

int __stdcall WSAGetLastError(void)
{
	switch (port_net_last_reason())
	{
	case PORT_NET_ERROR_NONE: return 0;
	case PORT_NET_ERROR_WOULD_BLOCK: return WSAEWOULDBLOCK;
	case PORT_NET_ERROR_UNREACHABLE: return WSAEHOSTUNREACH;
	default: return port_net_last_detail();
	}
}

int __stdcall ioctlsocket(long s, long command, DWORD *argument)
{
	if (command != FIONBIO || !argument)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_set_nonblocking((int)s, *argument != 0);
}

int __stdcall closesocket(long s) { return port_net_close((int)s); }

long __stdcall socket(int family, int type, int protocol)
{
	int plain_family = family == AF_INET ? PORT_NET_FAMILY_IPV4 :
		family == port_console_ipv6 ? PORT_NET_FAMILY_IPV6 : 0;
	int kind = 0;
	if (type == SOCK_DGRAM && (protocol == IPPROTO_UDP || protocol == IPPROTO_VDP))
		kind = PORT_NET_DATAGRAM;
	else if (type == SOCK_STREAM && protocol == IPPROTO_TCP)
		kind = PORT_NET_STREAM;
	if (!plain_family || !kind)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_socket(plain_family, kind);
}

int __stdcall bind(long s, const struct sockaddr *address, int length)
{
	port_net_address plain;
	if (!port_address_in(address, length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_bind((int)s, &plain);
}

int __stdcall connect(long s, const struct sockaddr *address, int length)
{
	port_net_address plain;
	if (!port_address_in(address, length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_connect((int)s, &plain);
}

int __stdcall send(long s, const char *buffer, int length, int flags)
{
	if (flags)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_send((int)s, buffer, length);
}

int __stdcall recv(long s, char *buffer, int length, int flags)
{
	if (flags)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_receive((int)s, buffer, length);
}

int __stdcall sendto(long s, const char *buffer, int length, int flags, const struct sockaddr *to, int to_length)
{
	port_net_address plain;
	if (flags || !port_address_in(to, to_length, &plain))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_send_to((int)s, buffer, length, &plain);
}

/* function_b5060 0xb5060 passes a 0x1c-byte buffer and its size, and
   reads the size back to tell IPv4 (0x10) from IPv6 (0x1c) */
int __stdcall recvfrom(long s, char *buffer, int length, int flags, struct sockaddr *from, int *from_length)
{
	port_net_address plain;
	if (flags || (from && !from_length))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	int read = port_net_receive_from((int)s, buffer, length, &plain);
	if (read < 0 || !from)
		return read;
	int size = port_address_out(&plain, from, *from_length);
	if (!size)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	*from_length = size;
	return read;
}

int __stdcall setsockopt(long s, int level, int name, const char *value, int length)
{
	int option = port_option(level, name);
	LONG number;
	if (!option || !value || length < (int)sizeof(number))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	memcpy(&number, value, sizeof(number));
	return port_net_set_option((int)s, option, (int)number);
}

int __stdcall getsockopt(long s, int level, int name, char *value, int *length)
{
	int option = port_option(level, name);
	int number = 0;
	LONG result;
	if (!option || !value || !length || *length < (int)sizeof(result))
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_get_option((int)s, option, &number))
		return -1;
	result = number;
	memcpy(value, &result, sizeof(result));
	*length = sizeof(result);
	return 0;
}

int __stdcall shutdown(long s, int how)
{
	if (how != 2)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	return port_net_shutdown((int)s);
}

namespace
{

/* the milliseconds a wait may take: -1 for no limit, or the time limit
   rounded up; -2 for a limit that is not one */
int port_milliseconds(long seconds, long microseconds)
{
	if (seconds < 0 || microseconds < 0)
		return -2;
	if (seconds > 2000000)
		return 2000000000;
	return (int)(seconds * 1000 + (microseconds + 999) / 1000);
}

const BYTE port_set_bits[3] = { PORT_NET_READ, PORT_NET_WRITE, PORT_NET_ERROR };

}

#ifdef PORT_CONSOLE_SELECT
/* the console's sets (xtl_net.h) */
int __stdcall port_fd_isset(long s, fd_set *set)
{
	for (DWORD i = 0; i < set->port_count; i++)
		if (set->port_sockets[i] == s)
			return 1;
	return 0;
}

/* each set keeps only its ready sockets; the result is how many are left
   in all three, or -1 */
int __stdcall select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored;
	fd_set *sets[3] = { read_set, write_set, error_set };
	const BYTE *bits = port_set_bits;
	int sockets[3 * 64];
	BYTE wanted[3 * 64];
	BYTE ready[3 * 64];
	int count = 0;
	for (int k = 0; k < 3; k++)
	{
		if (!sets[k])
			continue;
		DWORD members = sets[k]->port_count < 64 ? sets[k]->port_count : 64;
		for (DWORD i = 0; i < members; i++)
		{
			int s = (int)sets[k]->port_sockets[i];
			int j = 0;
			while (j < count && sockets[j] != s)
				j++;
			if (j == count)
			{
				sockets[count] = s;
				wanted[count++] = 0;
			}
			wanted[j] |= bits[k];
		}
	}
	int milliseconds = timeout ? port_milliseconds(timeout->port_seconds, timeout->port_microseconds) : -1;
	if (milliseconds == -2)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_wait(count, sockets, wanted, ready, milliseconds) < 0)
		return -1;
	int total = 0;
	for (int k = 0; k < 3; k++)
	{
		if (!sets[k])
			continue;
		DWORD members = sets[k]->port_count < 64 ? sets[k]->port_count : 64;
		DWORD kept = 0;
		for (DWORD i = 0; i < members; i++)
		{
			int s = (int)sets[k]->port_sockets[i];
			int j = 0;
			while (sockets[j] != s)
				j++;
			if (ready[j] & bits[k])
				sets[k]->port_sockets[kept++] = s;
		}
		sets[k]->port_count = kept;
		total += (int)kept;
	}
	return total;
}
#endif

#ifdef PORT_HOST_SELECT
/* The host's sets (a compiler layer whose C headers are the host's): the
   game's call comes here (xtl_net.h). The sockets are found by testing
   every number a set can hold, since the game's first argument is 0; at
   most as many as the console's three sets hold (3 x 64). Each set then
   keeps only its ready sockets, and the result is how many are left in
   all three, or -1. */
int __stdcall port_select(int ignored, fd_set *read_set, fd_set *write_set, fd_set *error_set, const struct timeval *timeout)
{
	(void)ignored;
	fd_set *sets[3] = { read_set, write_set, error_set };
	int sockets[3 * 64];
	BYTE wanted[3 * 64];
	BYTE ready[3 * 64];
	int count = 0;
	for (int s = 0; s < FD_SETSIZE; s++)
	{
		BYTE want = 0;
		for (int k = 0; k < 3; k++)
			if (sets[k] && FD_ISSET(s, sets[k]))
				want |= port_set_bits[k];
		if (!want)
			continue;
		if (count == 3 * 64)
			return port_net_fail(PORT_NET_ERROR_OTHER);
		sockets[count] = s;
		wanted[count++] = want;
	}
	int milliseconds = timeout ? port_milliseconds(timeout->tv_sec, timeout->tv_usec) : -1;
	if (milliseconds == -2)
		return port_net_fail(PORT_NET_ERROR_OTHER);
	if (port_net_wait(count, sockets, wanted, ready, milliseconds) < 0)
		return -1;
	int total = 0;
	for (int k = 0; k < 3; k++)
		if (sets[k])
			FD_ZERO(sets[k]);
	for (int j = 0; j < count; j++)
	{
		for (int k = 0; k < 3; k++)
		{
			if (sets[k] && (ready[j] & port_set_bits[k]))
			{
				FD_SET(sockets[j], sets[k]);
				total++;
			}
		}
	}
	return total;
}
#endif

/* ---- keys ---------------------------------------------------------------
   transport_security_create_key 0x7a8a0 creates a key for a session it
   hosts (not testing the result, so a failure clears both) and sets the
   identifier's top four bits itself; transport_security_register_key
   0x7a920 registers it, or a peer's, and keeps it only on 0;
   online_result_register 0xb3a70 does the same. No caller reads
   XNetUnregisterKey's result. */

int __stdcall XNetCreateKey(XNKID *kid, XNKEY *key)
{
	if (!kid || !key)
		return 1;
	if (port_net_random(kid, sizeof(*kid)) == 0 && port_net_random(key, sizeof(*key)) == 0)
		return 0;
	memset(kid, 0, sizeof(*kid));
	memset(key, 0, sizeof(*key));
	return 1;
}

int __stdcall XNetRegisterKey(const XNKID *kid, const XNKEY *key)
{
	if (!kid || !key)
		return 1;
	port_key *entry = port_find_key(kid);
	if (entry)
	{
		entry->uses++;
		return 0;
	}
	for (int i = 0; i < port_key_capacity; i++)
	{
		if (!port_keys[i].uses)
		{
			port_keys[i].uses = 1;
			port_keys[i].kid = *kid;
			port_keys[i].key = *key;
			return 0;
		}
	}
	return 1;                          /* all 8 in use */
}

int __stdcall XNetUnregisterKey(const XNKID *kid)
{
	port_key *entry = kid ? port_find_key(kid) : NULL;
	if (!entry)
		return 1;
	if (--entry->uses == 0)
		memset(entry, 0, sizeof(*entry));
	return 0;
}

/* ---- connections --------------------------------------------------------
   function_07acc0 0x7acc0 asks for a connection and goes on only on 0;
   network_observer_channel_forget_address 0x784a0 makes the same call
   when it forgets an address and ignores the result. A native peer's
   address is its host address, so the call has nothing to set up, and
   every address is connected. */

int __stdcall XNetConnect(IN_ADDR address) { (void)address; return 0; }

DWORD __stdcall XNetGetConnectStatus(IN_ADDR address) { (void)address; return port_connected; }

#endif
