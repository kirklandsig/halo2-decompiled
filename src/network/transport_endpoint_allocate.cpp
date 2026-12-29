// @flags /O2 /arch:SSE /Gr
// Creates the transport endpoints through which the network link sends and receives packets.
// Each endpoint starts without an open socket.

#include "globals.h"
#include "network_socket.h"
#include <xtl.h>
#include "transport_endpoint_allocate.h"
#include "layout_checks.h"

CHECK_SIZE(s_transport_endpoint, 8);

PRIVATE s_transport_endpoint *transport_endpoint_initialize(s_transport_endpoint *endpoint, word protocol)
{
	if (endpoint)
	{
		endpoint->socket = NONE;
		endpoint->flags = 0;
		endpoint->type = protocol;
	}

	return endpoint;
}

PRIVATE s_transport_endpoint *transport_endpoint_allocate()
{
	s_transport_endpoint *endpoint = (s_transport_endpoint *)VirtualAlloc(0, sizeof(s_transport_endpoint),
		MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);

	// The allocation failure is reported by the null pointer. The error code is discarded.
	if (!endpoint)
		GetLastError();

	return endpoint;
}

// Creates an endpoint without a socket and saves the protocol for transport_endpoint_open_for_type.
// Returns null if the transport layer has not started or the allocation fails.
// @retail 0xb4d50
s_transport_endpoint *transport_endpoint_allocate(word protocol)
{
	s_transport_endpoint *endpoint = 0;

	if (g_transport_globals.initialized && g_transport_globals.started)
	{
		endpoint = transport_endpoint_allocate();
		endpoint = transport_endpoint_initialize(endpoint, protocol);
	}

	return endpoint;
}
