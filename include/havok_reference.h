/* Game code releases references to physics objects here. The cache owns objects in its loaded data. */

#ifndef HAVOK_REFERENCE_H
#define HAVOK_REFERENCE_H

#include "base_definitions.h"

/* The deleting destructor occupies the first virtual slot. The allocation size is at offset 4
   and the reference count is at offset 6. */
class c_havok_reference_counted
{
public:
	virtual ~c_havok_reference_counted() {}

	word allocation_size;
	short reference_count;
};

/* The test covers the loaded map's tag data and includes the address just past its end.
   With no map loaded, only the base address passes. */
bool __cdecl havok_object_is_cache_resident(long value);

/* The last release deletes an ordinary object but restores a cached object to one reference. */
__forceinline void havok_reference_remove(c_havok_reference_counted *object)
{
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			delete object;
		}
	}
}

#endif
