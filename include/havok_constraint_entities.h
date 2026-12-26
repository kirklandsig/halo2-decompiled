/* Each body keeps a list of constraints to notify when it leaves the world or is destroyed. */

#ifndef HAVOK_CONSTRAINT_ENTITIES_H
#define HAVOK_CONSTRAINT_ENTITIES_H

#include "havok_growable_array.h"

class hkWorld;

/* Removal clears the listener's slot. If the body belongs to a world, it queues the list for compaction. */
class c_havok_constraint_entity_view
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x88 - 0xc];
	void **listeners;
	long listener_count;

	/* Returns -1 if the listener is absent. */
	long index_of(void *listener) const
	{
		for (long i = 0; i < listener_count; i++)
			if (listeners[i] == listener)
				return i;
		return -1;
	}

	/* Requires a registered listener. An absent listener would select the slot before the array. */
	void havok_entity_remove_constraint_listener(void *listener);
};

HAVOK_GROWABLE_ARRAY(entity_listener_array, long);

/* Registration appends the constraint address to the same list. */
class c_havok_entity_listener_list
{
public:
	char unknown0[0x88];
	entity_listener_array words;
	void havok_entity_add_constraint_listener(long listener);
};

#endif
