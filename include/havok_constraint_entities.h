#ifndef HAVOK_CONSTRAINT_ENTITIES_H
#define HAVOK_CONSTRAINT_ENTITIES_H
// Havok (third-party physics library): two views of a body that show its list of the constraints that listen
// to it, one for taking a constraint off the list and one for adding it.
#include "havok_growable_array.h"

class hkWorld;
class c_havok_constraint_entity_view
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x88 - 0xc];
	void **listeners;
	long listener_count;
	// Returns -1 if the listener is absent.
	long index_of(void *listener) const
	{
		for (long i = 0; i < listener_count; i++)
			if (listeners[i] == listener) return i;
		return -1;
	}
	void havok_entity_remove_constraint_listener(void *listener);
};
HAVOK_GROWABLE_ARRAY(entity_listener_array, long);
class c_havok_entity_listener_list
{
public:
	char unknown0[0x88];
	entity_listener_array words;
	void havok_entity_add_constraint_listener(long value);
};
#endif
