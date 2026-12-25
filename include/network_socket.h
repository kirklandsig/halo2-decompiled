/* A transport endpoint keeps the protocol and connection state for one socket.
   The packet link binds an endpoint to each local port it uses. */

#ifndef NETWORK_SOCKET_H
#define NETWORK_SOCKET_H

#include "base_definitions.h"
#include "globals.h"
#include "network_address_checks.h"
#include <xtl.h>

struct s_transport_endpoint
{
	long socket;
	union
	{
		word flags;
		struct
		{
			word connected : 1;
			word unknown1 : 3;
			word blocking : 1;
		};
	};
	short type;
};

bool transport_endpoint_open_at_local_address(s_transport_endpoint *endpoint, s_network_address_and_port const *address);
bool transport_endpoint_set_option(s_transport_endpoint *endpoint, short option, long value);
void transport_endpoint_close(s_transport_endpoint *endpoint);
short transport_endpoint_receive_from(s_transport_endpoint *endpoint, void *buffer, short length, s_network_address_and_port *address);
short transport_endpoint_send_to(s_transport_endpoint *endpoint, void const *buffer, short length, s_network_address_and_port const *address);

/* The packet link and outgoing connections use nonblocking sockets to avoid waiting for data.
   This succeeds without changing the socket if the transport is stopped. */
__forceinline bool transport_endpoint_set_nonblocking(s_transport_endpoint *endpoint)
{
	bool result = true;
	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		if (endpoint->socket == NONE)
			result = false;
		else if ((bool)(((dword)(short)endpoint->flags >> 4) & 1))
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

/* A read returns the byte count, -2 if it would block or -3 on another error. A zero-byte read clears the
   connection flags. A stopped transport or disconnected endpoint also returns zero, but leaves the
   flags alone. */
short __fastcall transport_endpoint_receive(s_transport_endpoint *endpoint, void *buffer, short length);

/* A send returns the byte count, -2 if it would block, -1 if the host is unreachable or -3 on other
   errors. A stopped transport or disconnected endpoint returns zero without sending. */
short __fastcall transport_endpoint_send(s_transport_endpoint *endpoint, void const *buffer, short length);

/* A nonblocking connection can still be pending when this returns true. The caller polls
   transport_endpoint_test_connection to check for completion. */
bool __fastcall transport_endpoint_begin_connection(
	s_transport_endpoint *endpoint, s_network_address_and_port const *address);

/* A successful poll with connected still false means the connection is in progress. */
bool __fastcall transport_endpoint_test_connection(s_transport_endpoint *endpoint, bool *connected);

#endif
