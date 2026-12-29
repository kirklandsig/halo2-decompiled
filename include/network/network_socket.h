/* A transport endpoint keeps the protocol and connection state for one socket.
   The packet link binds an endpoint to each local port it uses. */

#ifndef NETWORK_SOCKET_H
#define NETWORK_SOCKET_H

#include "base_definitions.h"
#include "globals.h"
#include "network_address_checks.h"
#include <xtl.h>

/* The protocol of an endpoint. */
enum e_transport_endpoint_protocol
{
	_transport_endpoint_udp = 2,
	_transport_endpoint_vdp,                /* the console's datagrams of data and voice */
	_transport_endpoint_tcp
};

enum { _transport_endpoint_may_wait_bit = 4 };  /* in s_transport_endpoint::flags */

/* In s_transport_endpoint::flags, connected is _transport_endpoint_has_connection_flag
   and blocking is _transport_endpoint_may_wait_flag. */
enum e_transport_endpoint_flags
{
	_transport_endpoint_has_connection_flag = 0x1,
	_transport_endpoint_may_wait_flag = 1 << _transport_endpoint_may_wait_bit, /* a read or send can wait */
	_transport_endpoint_unprotected_flag = 0x40, /* s_http_connection::connect sets this to request no encryption */

	/* Connection sets bits 0 and 5. A zero-byte read clears bits 0, 2 and 5. Of these, only bit 0 is tested. */
	k_transport_endpoint_set_at_connection_flags = 0x20 | _transport_endpoint_has_connection_flag,
	k_transport_endpoint_cleared_at_end_flags = 0x24 | _transport_endpoint_has_connection_flag
};

/* The settings of an endpoint's socket that transport_endpoint_set_option can change. */
enum e_transport_endpoint_option
{
	_transport_endpoint_option_reuse_address,
	_transport_endpoint_option_linger,
	_transport_endpoint_option_broadcast,
	_transport_endpoint_option_send_buffer,
	_transport_endpoint_option_receive_buffer,
	_transport_endpoint_option_unprotected          /* takes the address of the online library's client */
};

/* What reading and sending return instead of a count of bytes. */
enum e_transport_result
{
	_transport_result_error = -3,
	_transport_result_would_block,
	_transport_result_host_unreachable
};

/* One socket owned by a packet link or a connection. */
struct s_transport_endpoint
{
	long socket;  /* NONE while closed */
	union
	{
		word flags;
		struct
		{
			word connected : 1;
			word unidentified_flags : 3;  /* A zero-byte read clears bit 2 of flags. */
			word blocking : 1;  /* Set for a nonzero receive buffer, cleared on switching to nonblocking. */
		};
	};
	short type;                     /* an e_transport_endpoint_protocol */
};

/* Open the socket and return true if it binds to the local port.
   An all-zero IPv4 address accepts traffic on any local address.
   If the bind fails, return false and leave the socket open. */
bool transport_endpoint_open_at_local_address(
	s_transport_endpoint *endpoint, s_network_address_and_port const *address);

/* Set an e_transport_endpoint_option and return true if the socket library accepts it.
   Only _transport_endpoint_option_unprotected takes an address in setting. */
bool transport_endpoint_set_option(s_transport_endpoint *endpoint, short option, long setting);

/* Shut down a connected socket before closing. Clear the handle and flags even if transport has stopped. */
void transport_endpoint_close(s_transport_endpoint *endpoint);

/* Read a datagram and its sender. Return a byte count or an e_transport_result, including an error
   when transport is stopped. */
short transport_endpoint_receive_from(
	s_transport_endpoint *endpoint, void *buffer, short length, s_network_address_and_port *address);

/* Send length bytes to one address. Return a byte count or an e_transport_result.
   A stopped transport or an unsupported address length gives _transport_result_error. */
short transport_endpoint_send_to(
	s_transport_endpoint *endpoint, void const *buffer, short length, s_network_address_and_port const *address);

/* Switch the socket to nonblocking mode and return true if the switch succeeds or no change is needed.
   The packet link and outgoing connections use this mode to avoid waiting for data.
   A stopped transport returns true without changing the socket.
   A running transport returns false if the endpoint has no socket. */
__forceinline bool transport_endpoint_set_nonblocking(s_transport_endpoint *endpoint)
{
	bool result = true;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		if (endpoint->socket == NONE)
			result = false;
		else if ((bool)(((dword)(short)endpoint->flags >> (long)_transport_endpoint_may_wait_bit) & 1))
		{
			dword argument = 1;
			if (ioctlsocket(endpoint->socket, FIONBIO, &argument) == 0)
				endpoint->blocking = false;
			else
			{
				WSAGetLastError();
				result = false;
			}
		}
	}
	return result;
}

/* Read bytes from the connected peer and return the byte count or an e_transport_result.
   A zero-byte read clears the connection flags. A stopped transport or disconnected endpoint
   also returns zero, but leaves the flags alone. */
short __fastcall transport_endpoint_receive(s_transport_endpoint *endpoint, void *buffer, short length);

/* Send bytes to the connected peer and return the byte count or an e_transport_result.
   A stopped transport or disconnected endpoint returns zero without sending. */
short __fastcall transport_endpoint_send(s_transport_endpoint *endpoint, void const *buffer, short length);

/* Start a nonblocking connection and return true if it opens or is still pending.
   The caller polls transport_endpoint_test_connection to check for completion. */
bool __fastcall transport_endpoint_begin_connection(
	s_transport_endpoint *endpoint, s_network_address_and_port const *address);

/* Poll the connection without waiting and return true if it is open or still in progress.
   After a true result, connected tells whether the connection is open.
   Return false if the attempt or the check itself fails. */
bool __fastcall transport_endpoint_test_connection(s_transport_endpoint *endpoint, bool *connected);

#endif
