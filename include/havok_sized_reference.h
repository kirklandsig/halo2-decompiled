/* Reference-counted base class for physics services and collision agents, with a stored block size for
   deletion. An instance starts with one reference or can keep a count supplied by its owner. */

#ifndef HAVOK_SIZED_REFERENCE_H
#define HAVOK_SIZED_REFERENCE_H

#include "havok_referenced_objects.h"

/* The header matches c_havok_referenced_object. Services and agents here share a delete
   operator that returns their block under the reference memory class. */
class c_sized_reference_base
{
public:
	unsigned short size_and_flags;
	unsigned short reference_count;

	c_sized_reference_base() { reference_count = 1; }

	/* The preserve_reference overload leaves both fields as the caller set them. */
	explicit c_sized_reference_base(c_havok_referenced_object::preserve_reference) {}
	virtual ~c_sized_reference_base() {}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_sized_reference_base *)object)->size_and_flags, k_havok_reference_memory_class);
	}
};

#endif
