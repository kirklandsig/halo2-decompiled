#ifndef HAVOK_SIZED_REFERENCE_H
#define HAVOK_SIZED_REFERENCE_H
#include "havok_referenced_objects.h"
// Sized reference base shared with the existing deleting destructor at a9ef0.
class c_sized_reference_base
{
public:
	unsigned short memory_size;
	unsigned short reference_count;
	c_sized_reference_base() { reference_count = 1; }
	explicit c_sized_reference_base(c_havok_referenced_object::preserve_reference) {}
	virtual ~c_sized_reference_base() {}
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_sized_reference_base *)object)->memory_size, 0x10);
	}
};
#endif
