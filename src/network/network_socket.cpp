// @flags /O2 /arch:SSE /Gr
/* An endpoint keeps the protocol and connection state of one socket. The first local or remote address
   selects the socket family, IPv4 or IPv6.
   The packet link gets its endpoints from transport_endpoint_allocate and sends packets to individual
   addresses. Start at transport_endpoint_open_at_local_address.
   The game results upload connects to a server. Start at transport_endpoint_begin_connection. */

#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"
#include "network_address_checks.h"
#include "network_socket.h"
#include <xtl.h>
#include <string.h>

bool transport_endpoint_open_for_type(s_transport_endpoint *endpoint, s_network_address_and_port const *address);

enum
{
	k_socket_error = -1,
	k_socket_no_flags = 0,
	k_socket_shutdown_both = 2,
	k_ipv6_address_family = 0x17
};

/* Both forms store the port and address in network byte order. IPv4 uses only the first
   16 bytes, including eight bytes of padding. For IPv6 the address starts after ipv4_address. */
struct s_socket_address
{
	short family;
	word port;
	dword ipv4_address;
	word ipv6_address[k_ipv6_address_word_count];
	dword scope;
};
CHECK_SIZE(s_socket_address, 0x1c);
CHECK_OFFSET(s_socket_address, ipv6_address, 8);

enum
{
	k_ipv4_socket_address_length = 16,
	k_ipv6_socket_address_length = sizeof(s_socket_address)
};

static inline word byte_swap_word(word word_to_swap)
{
	return (word)((word_to_swap >> 8) | (word_to_swap << 8));
}

/* The macro preserves the order of reads in the original's code. */
#define byte_swap_long(value) ((((value) & 0xff0000) | ((value) >> 16)) >> 8 | ((((value) << 16) | ((value) & 0xff00)) << 8))

bool transport_address_to_socket_address(
	s_network_address_and_port const *address, long *sockaddr_length, s_socket_address *socket_address);

/* A socket option of the console's network library that has no name there. The socket then sends and receives without
   encryption and without proof of who the other machine is. */
enum
{
	k_socket_unprotected_option = 0x4001
};

/* The online library's own pointer to its client object. */
class CXo;
extern CXo *g_pXo;

// Translate an endpoint option to the name the socket library accepts.
// @retail 0xb4da0 standard
long __stdcall transport_endpoint_option_name(short option)
{
	switch (option)
	{
	case _transport_endpoint_option_reuse_address:
		return SO_REUSEADDR;
	case _transport_endpoint_option_linger:
		return SO_LINGER;
	case _transport_endpoint_option_broadcast:
		return SO_BROADCAST;
	case _transport_endpoint_option_send_buffer:
		return SO_SNDBUF;
	case _transport_endpoint_option_receive_buffer:
		return SO_RCVBUF;
	case _transport_endpoint_option_unprotected:
		return k_socket_unprotected_option;
	default:
		return NONE;
	}
}

// Reads an option of the endpoint's socket. An unavailable option reads as zero, the same as one that is turned off.
// @retail 0xb4e00
long transport_endpoint_get_option(s_transport_endpoint *endpoint, short option)
{
	long option_value = 0;
	if (g_transport_globals.initialized && g_transport_globals.started && endpoint->socket != NONE)
	{
		short option_name = (short)transport_endpoint_option_name(option);
		if (option_name != NONE)
		{
			long length = sizeof(option_value);
			if (getsockopt(endpoint->socket, SOL_SOCKET, option_name, (char *)&option_value, (int *)&length))
				WSAGetLastError();
		}
	}
	return option_value;
}

// Set an option on the endpoint's socket and return true if the socket library accepts it.
// The unprotected option takes the address of its data. All others take the value itself.
// @retail 0xb4e70
bool transport_endpoint_set_option(s_transport_endpoint *endpoint, short option, long setting)
{
	bool result = false;
	if (g_transport_globals.initialized && g_transport_globals.started && endpoint->socket != NONE)
	{
		short option_name = (short)transport_endpoint_option_name(option);
		if (option_name != NONE)
		{
			char const *option_value = (char const *)&setting;
			if (option == _transport_endpoint_option_unprotected)
				option_value = (char const *)setting;
			if (setsockopt(endpoint->socket, SOL_SOCKET, option_name, option_value, sizeof(setting)))
				WSAGetLastError();
			else
				result = true;
		}
	}
	return result;
}

// Open the endpoint's socket and return true if it binds to the local address.
// The packet link uses this to bind each socket to a local port before sending or receiving packets.
// A failed bind leaves the socket open.
// @retail 0xb4ed0
bool transport_endpoint_open_at_local_address(s_transport_endpoint *endpoint, s_network_address_and_port const *address)
{
	bool result = false;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		s_socket_address socket_address;
		long sockaddr_length;
		if (transport_address_to_socket_address(address, &sockaddr_length, &socket_address) &&
			transport_endpoint_open_for_type(endpoint, address))
		{
			if (bind(endpoint->socket, (sockaddr const *)&socket_address, sockaddr_length) == 0)
				result = true;
			else
				WSAGetLastError();
		}
	}
	return result;
}

// Closes the endpoint's socket. A connected one shuts down both directions first. Even with transport stopped,
// the endpoint drops its socket handle and clears its flags.
// @retail 0xb4f50
void transport_endpoint_close(s_transport_endpoint *endpoint)
{
	if (endpoint->socket != NONE && g_transport_globals.initialized && g_transport_globals.started)
	{
		if (endpoint->flags & _transport_endpoint_has_connection_flag)
		{
			if (shutdown(endpoint->socket, k_socket_shutdown_both))
				WSAGetLastError();
		}
		if (closesocket(endpoint->socket))
			WSAGetLastError();
	}
	endpoint->socket = NONE;
	endpoint->flags = 0;
}

// Convert a transport address and port to network byte order and return true for an IPv4 or IPv6 address length.
// An unsupported length returns false, leaves the socket address untouched and sets its length to zero.
// IPv6 leaves the scope and the ipv4_address field untouched.
// @retail 0xb5470
bool transport_address_to_socket_address(
	s_network_address_and_port const *address, long *sockaddr_length, s_socket_address *socket_address)
{
	*sockaddr_length = 0;
	bool result = false;
	switch (address->address_length)
	{
	case k_ipv4_address_length:
		socket_address->family = AF_INET;
		socket_address->ipv4_address = byte_swap_long(address->ipv4_address);
		socket_address->port = byte_swap_word(address->port);
		*sockaddr_length = k_ipv4_socket_address_length;
		result = true;
		break;
	case k_ipv6_address_length:
		socket_address->family = k_ipv6_address_family;
		for (long word_index = 0; word_index < k_ipv6_address_word_count; word_index++)
			socket_address->ipv6_address[word_index] = byte_swap_word(address->ipv6_address[word_index]);
		socket_address->port = byte_swap_word(address->port);
		*sockaddr_length = k_ipv6_socket_address_length;
		result = true;
		break;
	}
	return result;
}

// Reads bytes from the connected peer. Returns the byte count or an e_transport_result.
// A zero-byte read clears the connection flags. A stopped transport or disconnected endpoint
// also returns zero, but leaves the flags alone.
// @retail 0xb4fa0
short transport_endpoint_receive(s_transport_endpoint *endpoint, void *buffer, short length)
{
	short result = 0;
	if (g_transport_globals.initialized && g_transport_globals.started &&
		(endpoint->flags & _transport_endpoint_has_connection_flag))
	{
		result = (short)recv(endpoint->socket, (char *)buffer, length, k_socket_no_flags);
		if (result == k_socket_error)
			return WSAGetLastError() == WSAEWOULDBLOCK ? _transport_result_would_block : _transport_result_error;
		if (result == 0)
			endpoint->flags &= ~k_transport_endpoint_cleared_at_end_flags;
	}
	return result;
}

// Send bytes to the connected peer. Keep this function out of line in the original compiler.
__declspec(noinline) short transport_endpoint_send(s_transport_endpoint *endpoint, void const *buffer, short length);

// Sends bytes to the connected peer. Returns the byte count or an e_transport_result.
// A stopped transport or disconnected endpoint returns zero without sending.
// @retail 0xb5000
short transport_endpoint_send(s_transport_endpoint *endpoint, void const *buffer, short length)
{
	short result = 0;
	if (g_transport_globals.initialized && g_transport_globals.started &&
		(endpoint->flags & _transport_endpoint_has_connection_flag))
	{
		result = (short)send(endpoint->socket, (char const *)buffer, length, k_socket_no_flags);
		if (result == k_socket_error)
		{
			long error;
			switch (WSAGetLastError())
			{
			case WSAEWOULDBLOCK:
				error = _transport_result_would_block;
				break;
			case WSAEHOSTUNREACH:
				error = _transport_result_host_unreachable;
				break;
			default:
				error = _transport_result_error;
				break;
			}
			return (short)error;
		}
	}
	return result;
}

// Convert a socket address and port from network byte order and return true for an IPv4 or IPv6 socket address length.
// The length selects the transport address format. An unknown length clears the destination and returns false.
// @retail 0xb5560
bool socket_address_to_transport_address(
	s_socket_address const *socket_address, long sockaddr_length, s_network_address_and_port *address)
{
	bool result = false;
	switch (sockaddr_length)
	{
	case k_ipv4_socket_address_length:
		address->ipv4_address = byte_swap_long(socket_address->ipv4_address);
		address->port = byte_swap_word(socket_address->port);
		address->address_length = k_ipv4_address_length;
		result = true;
		break;
	case k_ipv6_socket_address_length:
		for (long word_index = 0; word_index < k_ipv6_address_word_count; word_index++)
			address->ipv6_address[word_index] = byte_swap_word(socket_address->ipv6_address[word_index]);
		address->port = byte_swap_word(socket_address->port);
		address->address_length = k_ipv6_address_length;
		result = true;
		break;
	default:
		memset(address, 0, sizeof(*address));
		break;
	}
	return result;
}

// Reads one packet and its sender's address. Returns the byte count or an e_transport_result, and clears the address
// if its length is unknown. A stopped transport returns _transport_result_error. A nonblocking read with no packet
// returns _transport_result_would_block.
// @retail 0xb5060
short transport_endpoint_receive_from(
	s_transport_endpoint *endpoint, void *buffer, short length, s_network_address_and_port *address)
{
	union
	{
		char bytes[k_ipv6_socket_address_length];
		s_socket_address address;
	} socket_address = {0};
	long sockaddr_length = sizeof(socket_address);
	short result = _transport_result_error;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		short received = (short)recvfrom(endpoint->socket, (char *)buffer, length, k_socket_no_flags,
			(sockaddr *)&socket_address, (int *)&sockaddr_length);
		if (received == k_socket_error)
			result = WSAGetLastError() == WSAEWOULDBLOCK ? _transport_result_would_block : _transport_result_error;
		else
		{
			socket_address_to_transport_address(&socket_address.address, sockaddr_length, address);
			result = received;
		}
	}
	return result;
}

// Sends one packet to an address. Returns the byte count or an e_transport_result.
// @retail 0xb5110
short transport_endpoint_send_to(
	s_transport_endpoint *endpoint, void const *buffer, short length, s_network_address_and_port const *address)
{
	short result = _transport_result_error;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		s_socket_address socket_address;
		long sockaddr_length;
		if (transport_address_to_socket_address(address, &sockaddr_length, &socket_address))
		{
			short sent = (short)sendto(endpoint->socket, (char const *)buffer, length, k_socket_no_flags,
				(sockaddr const *)&socket_address, sockaddr_length);
			if (sent == k_socket_error)
			{
				long error = WSAGetLastError();
				if (error == WSAEWOULDBLOCK)
					result = _transport_result_would_block;
				else if (error == WSAEHOSTUNREACH)
					result = _transport_result_host_unreachable;
				else
					result = _transport_result_error;
				/* The empty loop keeps the three ways out of the original apart. */
				do
				{
				}
				while (false);
			}
			else
				result = sent;
		}
	}
	return result;
}

// Start a nonblocking connection to the remote address and return true if it opens or is still pending.
// The caller polls transport_endpoint_test_connection to check for completion.
// A failed connection attempt can leave the socket open.
// @retail 0xb51b0
bool transport_endpoint_begin_connection(s_transport_endpoint *endpoint, s_network_address_and_port const *address)
{
	bool result = false;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		s_socket_address socket_address;
		long sockaddr_length;
		if (transport_address_to_socket_address(address, &sockaddr_length, &socket_address) &&
			transport_endpoint_open_for_type(endpoint, address))
		{
			// To request traffic without encryption, pass the network library the address of the online library's
			// client.
			if (endpoint->flags & _transport_endpoint_unprotected_flag)
				transport_endpoint_set_option(endpoint, _transport_endpoint_option_unprotected, (long)g_pXo);
			if (!transport_endpoint_set_nonblocking(endpoint))
				WSAGetLastError();
			else
			{
				if (connect(endpoint->socket, (sockaddr const *)&socket_address, sockaddr_length) == 0)
					endpoint->flags |= k_transport_endpoint_set_at_connection_flags;
				else if (WSAGetLastError() != WSAEWOULDBLOCK)
					goto done;
				result = true;
			}
		}
	}
done:
	return result;
}

// Poll the connection without waiting and return true if it is open or still in progress.
// After a true result, connected tells whether the connection is open.
// Return false if the attempt from transport_endpoint_begin_connection or the check itself fails.
// @retail 0xb52b0
bool transport_endpoint_test_connection(s_transport_endpoint *endpoint, bool *connected)
{
	bool result = false;
	fd_set write_set = {0};
	fd_set error_set = {0};
	*connected = false;
	timeval timeout = {0, 0};
	if (g_transport_globals.initialized && g_transport_globals.started && endpoint->socket != NONE)
	{
		FD_SET(endpoint->socket, &write_set);
		FD_SET(endpoint->socket, &error_set);
		if (select(0, NULL, &write_set, &error_set, &timeout) != k_socket_error)
		{
			if (!FD_ISSET(endpoint->socket, &error_set))
			{
				result = true;
				if (FD_ISSET(endpoint->socket, &write_set))
				{
					endpoint->flags |= k_transport_endpoint_set_at_connection_flags;
					*connected = result;
				}
			}
		}
		else
			WSAGetLastError();
	}
	return result;
}

// Return true if the endpoint already has a socket or can open one for its protocol and the address family.
// An endpoint that has a socket keeps it.
// A nonzero receive buffer size sets the endpoint's blocking flag, even when reusing an open socket.
// @retail 0xb53e0
bool transport_endpoint_open_for_type(s_transport_endpoint *endpoint, s_network_address_and_port const *address)
{
	bool result = false;
	if (endpoint->socket == NONE)
	{
		long socket_type = 0;
		long protocol = 0;
		long family = NONE;
		switch (endpoint->type)
		{
		case _transport_endpoint_udp:
			socket_type = SOCK_DGRAM;
			protocol = IPPROTO_UDP;
			break;
		case _transport_endpoint_vdp:
			socket_type = SOCK_DGRAM;
			protocol = IPPROTO_VDP;
			break;
		case _transport_endpoint_tcp:
			socket_type = SOCK_STREAM;
			protocol = IPPROTO_TCP;
			break;
		}
		switch (address->address_length)
		{
		case k_ipv4_address_length:
			family = AF_INET;
			break;
		case k_ipv6_address_length:
			family = k_ipv6_address_family;
			break;
		}
		endpoint->socket = socket(family, socket_type, protocol);
	}
	if (endpoint->socket != NONE)
	{
		if (transport_endpoint_get_option(endpoint, _transport_endpoint_option_receive_buffer))
			endpoint->blocking = true;
		result = true;
	}
	else
		WSAGetLastError();
	return result;
}
