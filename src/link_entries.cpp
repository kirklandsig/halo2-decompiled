// @flags /O2 /Ob1 /arch:SSE /Gr
/* When a connection closes, link_remove_entry removes its route from the packet link's list.
   The last route takes its place. */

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
