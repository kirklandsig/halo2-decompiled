#ifndef HAVOK_WORLD_ISLAND_TRANSITIONS_H
#define HAVOK_WORLD_ISLAND_TRANSITIONS_H

#include "havok_referenced_objects.h"

struct s_havok_pending_deactivation_list
{
	c_havok_referenced_object **data;
	int size;

	int index_of(c_havok_referenced_object *entry) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == entry)
			{
				return i;
			}
		}
		return -1;
	}

	void fill_from_last(int index)
	{
		size--;
		data[index] = data[size];
	}
};

class c_havok_island_deactivation_queue
{
public:
	char unknown0[0x108];
	s_havok_pending_deactivation_list entries;

	void havok_world_cancel_body_deactivation(c_havok_referenced_object *entry);
};

#endif
