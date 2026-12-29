/* Reference-counted base class for physics services and collision agents, with a stored block size for
   deletion. An instance starts with one reference, unless its class picks the constructor that leaves the
   count unset. */

#ifndef PHYSLIB_SIZED_REFERENCE_H
#define PHYSLIB_SIZED_REFERENCE_H

#include "physlib_referenced_objects.h"

/* The header matches c_physlib_referenced_object. Services and agents here share a delete
   operator that returns their block under the reference memory class. */
class c_sized_reference_base
{
public:
	unsigned short size_and_flags;
	unsigned short reference_count;

	c_sized_reference_base() { reference_count = 1; }

	/* The preserve_reference overload writes neither field. In an allocated object the block size is already
	   there, stored by operator new. The count keeps whatever the memory held. */
	explicit c_sized_reference_base(c_physlib_referenced_object::preserve_reference) {}
	virtual ~c_sized_reference_base() {}
	static void __cdecl operator delete(void *object)
	{
		g_physlib_block_allocator->release_block(object,
			((c_sized_reference_base *)object)->size_and_flags, k_physlib_reference_memory_class);
	}
};

#endif
