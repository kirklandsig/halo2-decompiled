// @flags /O2 /Ob1 /arch:SSE /Gr
/* The link keeps its connections in a packed list. When link_connection_close removes
   an entry, the last one takes its place. */

#include "link_connection.h"

// @retail 0x92e00
bool link_remove_entry(s_link *link, long id)
{
	bool result = false;

	for (long index = 0; index < link->entry_count; index++)
	{
		if (link->entries[index].id == id)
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
