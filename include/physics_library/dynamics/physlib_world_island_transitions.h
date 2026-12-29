/* The world's queue of requests to put a body's island to sleep, and the call that cancels them.
   An island is a group of bodies that wake and sleep together.
   A sleep request follows the body if it changes islands. Activating the body asks the world
   to cancel its pending requests, even if the island is already awake. */

#ifndef PHYSLIB_WORLD_ISLAND_TRANSITIONS_H
#define PHYSLIB_WORLD_ISLAND_TRANSITIONS_H

#include "physlib_referenced_objects.h"

/* Each queued request holds one reference to the body. */
struct s_physlib_pending_deactivation_list
{
	c_physlib_referenced_object **data;
	int size;

	/* Return the first matching index or -1 if the body is absent. */
	int index_of(c_physlib_referenced_object *entry) const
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

	/* Remove a valid entry by moving the last request into its slot. */
	void fill_from_last(int index)
	{
		size--;
		data[index] = data[size];
	}
};

/* The part of the world that holds deferred island deactivations. */
class c_physlib_island_deactivation_queue
{
public:
	char unknown0[0x108];
	s_physlib_pending_deactivation_list entries;

	/* Cancel the body's pending sleep requests. Release one reference per request removed.
	   A duplicate moved into the current slot can survive the scan. */
	void physlib_world_cancel_body_deactivation(c_physlib_referenced_object *entry);
};

#endif
