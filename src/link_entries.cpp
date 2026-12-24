// @flags /O2 /Ob1 /arch:SSE /Gr
/* The link keeps its connections in a packed list. When link_connection_close removes
   an entry, the last one takes its place. */

#include "base_definitions.h"
#include "link_connection.h"

// @retail 0x92e00
bool link_remove_entry(s_link *link, long id)
{
	bool result = false;

	for (long i = 0; i < link->entry_count; i++)
	{
		if (link->entries[i].id == id)
		{
			link->entry_count--;
			result = true;
			if (i < link->entry_count)
				link->entries[i] = link->entries[link->entry_count];
			goto done;
		}
	}
done:
	return result;
}
