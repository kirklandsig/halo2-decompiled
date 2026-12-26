// @flags /O2 /Ob1 /arch:SSE /Gr
/* s_link is the connection code's view of c_packet_link. Its entries are the routes in
   m_routes, and each id is a connection index. Removing a route moves the last one into its slot. */

#include "link_connection.h"

// @retail 0x92e00
bool link_remove_entry(s_link *link, long connection_index)
{
	bool result = false;

	for (long index = 0; index < link->entry_count; index++)
	{
		if (link->entries[index].id == connection_index)
		{
			link->entry_count--;
			result = true;
			if (index < link->entry_count)
				link->entries[index] = link->entries[link->entry_count];
			goto done;
		}
	}
done:
	return result;
}
