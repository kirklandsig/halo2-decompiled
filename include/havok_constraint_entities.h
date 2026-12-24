#ifndef HAVOK_CONSTRAINT_ENTITIES_H
#define HAVOK_CONSTRAINT_ENTITIES_H
#include "growable_array_2d91d0.h"
// Existing canonical entity prefixes retained verbatim; they are different
// pre-existing views of the same retail entity, not new complete entity types.
class hkWorld;
class c_havok_constraint_entity_view
{
public:
	char unknown0[8];
	hkWorld *m_world;
	char unknown0c[0x88 - 0xc];
	void **listeners;
	long listener_count;
	long index_of(void *listener) const
	{
		for (long i = 0; i < listener_count; i++)
			if (listeners[i] == listener) return i;
		return -1;
	}
	void havok_entity_remove_constraint_listener(void *listener);
};
ELEMENTS_2D91D0(entity_listener_array, long);
class c_havok_entity_listener_list
{
public:
	char unknown0[0x88];
	entity_listener_array words;
	void havok_entity_add_constraint_listener(long value);
};
#endif
