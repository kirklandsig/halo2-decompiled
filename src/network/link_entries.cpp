// @flags /O2 /Ob1 /arch:SSE /Gr
/* Takes a connection out of the routes of a packet link when it closes. A route ties a peer's address, which can
   be a loopback address, to a connection (s_link_route in packet_link.h). network_link_add_route in
   link_endpoints_and_routes.cpp is the
   counterpart. */

#include "packet_link.h"
#include "link_connection.h"

// Removes the first route for a connection and returns true if it finds one. The last route takes the removed
// route's place unless the removed route was already last.
// @retail 0x92e00
bool network_link_remove_route(c_packet_link *link, long connection_index)
{
	bool result = false;

	for (long index = 0; index < link->m_route_count; index++)
	{
		if (link->m_routes[index].connection_index == connection_index)
		{
			link->m_route_count--;
			result = true;
			if (index < link->m_route_count)
				link->m_routes[index] = link->m_routes[link->m_route_count];
			goto done;
		}
	}
done:
	return result;
}
