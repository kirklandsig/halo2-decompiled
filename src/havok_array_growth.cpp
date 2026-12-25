// @flags /O2 /GL-
// Havok (third-party physics library): moving a growable array into a new block of memory. The top bit of an
// array's capacity says that the array does not own its block; such a block is left alone, and the new block
// always belongs to the array.
#include "havok_growable_array.h"
#include "havok_memory_copy.h"

// Moves an array into a new block with room for `capacity` elements, which must not be fewer than it holds.
// @retail 0x2d9160
void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size)
{
	s_havok_growable_array *self = (s_havok_growable_array *)array;
	void *data = g_havok_block_allocator->allocate_block(capacity * element_size, 0x12);
	havok_memory_copy_bytes(data, self->data, self->size * element_size);
	if ((self->capacity_and_flags & 0x80000000) == 0)
	{
		g_havok_block_allocator->release_block(self->data, (self->capacity_and_flags & 0x7fffffff) * element_size, 0x12);
	}
	self->data = data;
	self->capacity_and_flags = capacity;
}

// Moves an array into a block of twice its size, or of one element when it is empty.
// @retail 0x2d91d0
void __cdecl havok_array_double_capacity(void *array, long element_size)
{
	s_havok_growable_array *self = (s_havok_growable_array *)array;
	long capacity = self->size * 2;
	if (self->size == 0)
	{
		capacity = 1;
	}
	void *data = g_havok_block_allocator->allocate_block(capacity * element_size, 0x12);
	havok_memory_copy_bytes(data, self->data, self->size * element_size);
	if ((self->capacity_and_flags & 0x80000000) == 0)
	{
		g_havok_block_allocator->release_block(self->data, (self->capacity_and_flags & 0x7fffffff) * element_size, 0x12);
	}
	self->data = data;
	self->capacity_and_flags = capacity;
}
