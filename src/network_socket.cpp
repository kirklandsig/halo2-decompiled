// @flags /O2 /arch:SSE /Gr
/* The transport sends packets to individual addresses and exchanges bytes with connected peers.
   The first local or remote address selects the socket family for an endpoint
   created by transport_endpoint_allocate. */

#include "base_definitions.h"
#include "globals.h"
#include "network_address_checks.h"
#include "network_socket.h"
#include <xtl.h>
#include <string.h>

bool transport_endpoint_open_for_type(s_transport_endpoint *endpoint, s_network_address_and_port const *address);

/* The socket address takes 16 bytes for IPv4 and 28 bytes for IPv6.
   Both forms store the port and address in network byte order. */
struct s_socket_address
{
	short family;
	word port;
	dword ipv4_address;
	word ipv6_address[8];
	dword scope;
};

static inline word byte_swap_word(word value)
{
	return (word)((value >> 8) | (value << 8));
}

/* The macro preserves the order of reads in the original's code. */
#define byte_swap_long(value) ((((value) & 0xff0000) | ((value) >> 16)) >> 8 | ((((value) << 16) | ((value) & 0xff00)) << 8))

bool transport_address_to_socket_address(s_network_address_and_port const *address, long *sockaddr_length, s_socket_address *socket_address);

/* Callers pass the option number on the stack to match the original's code. */
// @retail 0xb4da0 standard
long __stdcall transport_endpoint_option_name(short option)
{
	switch (option)
	{
	case 0:
		return SO_REUSEADDR;
	case 1:
		return SO_LINGER;
	case 2:
		return SO_BROADCAST;
	case 3:
		return SO_SNDBUF;
	case 4:
		return SO_RCVBUF;
	case 5:
		return 0x4001;
	default:
		return NONE;
	}
}

// An unavailable option reads as zero, the same as an option that is turned off.
// @retail 0xb4e00
long transport_endpoint_get_option(s_transport_endpoint *endpoint, short option)
{
	long value = 0;
	if (g_transport_globals.initialized && g_transport_globals.started && endpoint->socket != NONE)
	{
		short name = (short)transport_endpoint_option_name(option);
		if (name != -1)
		{
			long length = sizeof(value);
			if (getsockopt(endpoint->socket, SOL_SOCKET, name, (char *)&value, (int *)&length))
				WSAGetLastError();
		}
	}
	return value;
}

// Option 5 takes the address of the option data. All other options take the value itself.
// @retail 0xb4e70
bool transport_endpoint_set_option(s_transport_endpoint *endpoint, short option, long value)
{
	bool result = false;
	if (g_transport_globals.initialized && g_transport_globals.started && endpoint->socket != NONE)
	{
		short name = (short)transport_endpoint_option_name(option);
		if (name != -1)
		{
			char const *option_value = (char const *)&value;
			if (option == 5)
				option_value = (char const *)value;
			if (setsockopt(endpoint->socket, SOL_SOCKET, name, option_value, sizeof(value)))
				WSAGetLastError();
			else
				result = true;
		}
	}
	return result;
}

// The packet link uses this to bind each socket to a local port before sending or receiving packets.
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

// Closing a connected socket shuts down both directions first. Even with transport stopped,
// the endpoint drops its socket handle and clears its flags.
// @retail 0xb4f50
void transport_endpoint_close(s_transport_endpoint *endpoint)
{
	if (endpoint->socket != NONE && g_transport_globals.initialized && g_transport_globals.started)
	{
		if (endpoint->flags & 1)
		{
			if (shutdown(endpoint->socket, 2))
				WSAGetLastError();
		}
		if (closesocket(endpoint->socket))
			WSAGetLastError();
	}
	endpoint->socket = NONE;
	endpoint->flags = 0;
}

// An unsupported address length leaves the socket address untouched and sets its length to zero.
// @retail 0xb5470
bool transport_address_to_socket_address(s_network_address_and_port const *address, long *sockaddr_length, s_socket_address *socket_address)
{
	*sockaddr_length = 0;
	bool result = false;
	switch (address->address_length)
	{
	case k_ipv4_address_length:
		socket_address->family = AF_INET;
		socket_address->ipv4_address = byte_swap_long(address->ipv4_address);
		socket_address->port = byte_swap_word(address->port);
		*sockaddr_length = 0x10;
		result = true;
		break;
	case k_ipv6_address_length:
		socket_address->family = 0x17;
		for (long i = 0; i < 8; i++)
			socket_address->ipv6_address[i] = byte_swap_word(address->ipv6_address[i]);
		socket_address->port = byte_swap_word(address->port);
		*sockaddr_length = 0x1c;
		result = true;
		break;
	}
	return result;
}

// A read returns the byte count, -2 if it would block or -3 on another error.
// A zero-byte read clears the connection flags. A stopped transport or disconnected endpoint
// also returns zero, but leaves the flags alone.
// @retail 0xb4fa0
short transport_endpoint_receive(s_transport_endpoint *endpoint, void *buffer, short length)
{
	short result = 0;
	if (g_transport_globals.initialized && g_transport_globals.started && (endpoint->flags & 1))
	{
		result = (short)recv(endpoint->socket, (char *)buffer, length, 0);
		if (result == -1)
			return WSAGetLastError() == WSAEWOULDBLOCK ? -2 : -3;
		if (result == 0)
			endpoint->flags &= ~0x25;
	}
	return result;
}

__declspec(noinline) short transport_endpoint_send(s_transport_endpoint *endpoint, void const *buffer, short length);

// A send returns the byte count, -2 if it would block, -1 if the host is unreachable or -3 on other errors.
// A stopped transport or disconnected endpoint returns zero without sending.
// @retail 0xb5000
short transport_endpoint_send(s_transport_endpoint *endpoint, void const *buffer, short length)
{
	short result = 0;
	if (g_transport_globals.initialized && g_transport_globals.started && (endpoint->flags & 1))
	{
		result = (short)send(endpoint->socket, (char const *)buffer, length, 0);
		if (result == -1)
		{
			long error;
			switch (WSAGetLastError())
			{
			case WSAEWOULDBLOCK:
				error = -2;
				break;
			case WSAEHOSTUNREACH:
				error = -1;
				break;
			default:
				error = -3;
				break;
			}
			return (short)error;
		}
	}
	return result;
}

// The address length selects the format. An unknown length clears the destination address.
// @retail 0xb5560
bool socket_address_to_transport_address(s_socket_address const *socket_address, long sockaddr_length, s_network_address_and_port *address)
{
	bool result = false;
	switch (sockaddr_length)
	{
	case 0x10:
		address->ipv4_address = byte_swap_long(socket_address->ipv4_address);
		address->port = byte_swap_word(socket_address->port);
		address->address_length = k_ipv4_address_length;
		result = true;
		break;
	case 0x1c:
		for (long i = 0; i < 8; i++)
			address->ipv6_address[i] = byte_swap_word(socket_address->ipv6_address[i]);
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

// A packet read supplies the sender's address and returns the byte count.
// It returns -2 if no packet is waiting or -3 on another error.
// @retail 0xb5060
short transport_endpoint_receive_from(s_transport_endpoint *endpoint, void *buffer, short length, s_network_address_and_port *address)
{
	union
	{
		char bytes[0x1c];
		s_socket_address address;
	} socket_address = {0};
	long sockaddr_length = sizeof(socket_address);
	short result = -3;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		short read = (short)recvfrom(endpoint->socket, (char *)buffer, length, 0, (sockaddr *)&socket_address, (int *)&sockaddr_length);
		if (read == -1)
			result = WSAGetLastError() == WSAEWOULDBLOCK ? -2 : -3;
		else
		{
			socket_address_to_transport_address(&socket_address.address, sockaddr_length, address);
			result = read;
		}
	}
	return result;
}

// A packet send returns the byte count, -2 if it would block, -1 if the host is unreachable
// or -3 on another error.
// @retail 0xb5110
short transport_endpoint_send_to(s_transport_endpoint *endpoint, void const *buffer, short length, s_network_address_and_port const *address)
{
	short result = -3;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		s_socket_address socket_address;
		long sockaddr_length;
		if (transport_address_to_socket_address(address, &sockaddr_length, &socket_address))
		{
			short sent = (short)sendto(endpoint->socket, (char const *)buffer, length, 0, (sockaddr const *)&socket_address, sockaddr_length);
			if (sent == -1)
			{
				long error = WSAGetLastError();
				if (error == WSAEWOULDBLOCK)
					result = -2;
				else if (error == WSAEHOSTUNREACH)
					result = -1;
				else
					result = -3;
				/* The empty loop preserves the three exits in the original's code. */
				do {} while (false);
			}
			else
				result = sent;
		}
	}
	return result;
}

/* Endpoint flag 0x40 requests this setting for option 5 before a connection starts. */
long g_transport_connect_option_value;

// A nonblocking connection can still be pending when this returns true.
// The caller polls transport_endpoint_test_connection to check for completion.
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
			if (endpoint->flags & 0x40)
				transport_endpoint_set_option(endpoint, 5, g_transport_connect_option_value);
			if (!transport_endpoint_set_nonblocking(endpoint))
				WSAGetLastError();
			else
			{
				if (connect(endpoint->socket, (sockaddr const *)&socket_address, sockaddr_length) == 0)
					endpoint->flags |= 0x21;
				else if (WSAGetLastError() != WSAEWOULDBLOCK)
					goto done;
				result = true;
			}
		}
	}
done:
	return result;
}

// A successful poll with connected still false means the connection is in progress.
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
		if (select(0, NULL, &write_set, &error_set, &timeout) != -1)
		{
			if (!FD_ISSET(endpoint->socket, &error_set))
			{
				result = true;
				if (FD_ISSET(endpoint->socket, &write_set))
				{
					endpoint->flags |= 0x21;
					*connected = result;
				}
			}
		}
		else
			WSAGetLastError();
	}
	return result;
}

// A nonzero receive buffer size sets the endpoint's blocking flag, even when reusing an open socket.
// @retail 0xb53e0
bool transport_endpoint_open_for_type(s_transport_endpoint *endpoint, s_network_address_and_port const *address)
{
	bool result = false;
	if (endpoint->socket == NONE)
	{
		long type = 0;
		long protocol = 0;
		long family = NONE;
		switch (endpoint->type)
		{
		case 2:
			type = SOCK_DGRAM;
			protocol = IPPROTO_UDP;
			break;
		case 3:
			type = SOCK_DGRAM;
			protocol = IPPROTO_VDP;
			break;
		case 4:
			type = SOCK_STREAM;
			protocol = IPPROTO_TCP;
			break;
		}
		switch (address->address_length)
		{
		case k_ipv4_address_length:
			family = AF_INET;
			break;
		case k_ipv6_address_length:
			family = 0x17;
			break;
		}
		endpoint->socket = socket(family, type, protocol);
	}
	if (endpoint->socket != NONE)
	{
		if (transport_endpoint_get_option(endpoint, 4))
			endpoint->blocking = true;
		result = true;
	}
	else
		WSAGetLastError();
	return result;
}
