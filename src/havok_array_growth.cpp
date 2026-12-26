// @flags /O2 /GL-
// Havok (third-party physics library): moving a growable array into a new block of memory. The top bit of an
// array's capacity says that the array does not own its block; such a block is left alone, and the new block
// always belongs to the array.
#include "havok_growable_array.h"
#include "havok_memory_copy.h"

enum
{
	_havok_memory_tag_array = 0x12
};

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff

// Moves an array into a new block with room for `capacity` elements, which must not be fewer than it holds.
// @retail 0x2d9160
void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size)
{
	s_havok_growable_array *self = (s_havok_growable_array *)array;
	void *new_block = g_havok_block_allocator->allocate_block(capacity * element_size, _havok_memory_tag_array);
	havok_memory_copy_bytes(new_block, self->data, self->size * element_size);
	if ((self->capacity_and_flags & k_havok_array_unowned_flag) == 0)
	{
		g_havok_block_allocator->release_block(self->data,
			(self->capacity_and_flags & k_havok_array_capacity_mask) * element_size, _havok_memory_tag_array);
	}
	self->data = new_block;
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
	void *new_block = g_havok_block_allocator->allocate_block(capacity * element_size, _havok_memory_tag_array);
	havok_memory_copy_bytes(new_block, self->data, self->size * element_size);
	if ((self->capacity_and_flags & k_havok_array_unowned_flag) == 0)
	{
		g_havok_block_allocator->release_block(self->data,
			(self->capacity_and_flags & k_havok_array_capacity_mask) * element_size, _havok_memory_tag_array);
	}
	self->data = new_block;
	self->capacity_and_flags = capacity;
}
