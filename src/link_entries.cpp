// @flags /O2 /Ob1 /arch:SSE /Gr
/* Removes the first route for a connection and returns true if it finds one.
   Closing a connection calls this function. The last route takes the removed route's
   place unless the removed route was already last. */

#include "packet_link.h"
#include "link_connection.h"

// @retail 0x92e00
bool link_remove_entry(c_packet_link *link, long connection_index)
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
