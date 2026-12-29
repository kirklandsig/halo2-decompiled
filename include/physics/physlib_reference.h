/* Game code releases references to physics objects here. The cache is the loaded map file. An object in its
   tag data belongs to the map and is never deleted, so its count goes back to one.
   The end of the file has what a call to a deleting destructor through a virtual slot needs. */

#ifndef PHYSLIB_REFERENCE_H
#define PHYSLIB_REFERENCE_H

#include "base_definitions.h"

/* The game uses this view of shapes and bodies when dropping a reference. */
class c_physlib_reference_counted
{
public:
	virtual ~c_physlib_reference_counted() {}

	word allocation_size; /* Bytes, with the high bit reserved for the name flag on named objects. */
	short reference_count;
};

/* Returns true for addresses from the base of the loaded map's tag data through the address
   just past its end, inclusive. With no map loaded, only the base address passes. */
bool __cdecl physlib_object_is_cache_resident(long address);

/* Drops one reference to the object. The last release deletes an ordinary object
   but restores a cached object to one reference. */
__forceinline void physlib_reference_remove(c_physlib_reference_counted *object)
{
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			delete object;
		}
	}
}

/* The first virtual slot of these objects is the compiler's deleting destructor. This bit in its argument
   asks it to free the object's memory as well. */
#define k_physlib_destroy_free_storage_flag 1

/* Readers and writers release a stream through its first virtual slot. */
class c_physlib_stream_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

#endif
