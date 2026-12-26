/* Physics services and collision agents can keep a reference count supplied by their owner. */

#ifndef HAVOK_SIZED_REFERENCE_H
#define HAVOK_SIZED_REFERENCE_H

#include "havok_referenced_objects.h"

/* Services and agents return their block with the size in bytes recorded at allocation. */
class c_sized_reference_base
{
public:
	unsigned short memory_size;
	unsigned short reference_count;

	c_sized_reference_base() { reference_count = 1; }

	/* The preserve_reference overload leaves both fields as the caller set them. */
	explicit c_sized_reference_base(c_havok_referenced_object::preserve_reference) {}
	virtual ~c_sized_reference_base() {}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_sized_reference_base *)object)->memory_size, k_havok_reference_memory_class);
	}
};

#endif
