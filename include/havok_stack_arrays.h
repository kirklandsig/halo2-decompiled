/* These temporary arrays use the allocator's stack for 4, 8 and 16 byte elements.
   They retain the original block even if the array grows into a separate buffer. */

#ifndef HAVOK_STACK_ARRAYS_H
#define HAVOK_STACK_ARRAYS_H

#include "havok_overlap_pair.h"
#include "havok_referenced_objects.h"
#include <xmmintrin.h>

/* Returns size bytes from the scratch stack or a new overflow page.
   The caller rounds size up to a multiple of 16 bytes before allocation
   and releases blocks in reverse order. */
inline void *havok_stack_array_allocate(long size)
{
	c_havok_memory_allocator *memory = g_havok_block_allocator;
	long free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}

/* Declares the base array whose destructor releases the current buffer if the array owns it.
   The high bit of the capacity tells the destructor to leave the buffer alone. */
#define HAVOK_OWNED_ARRAY(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_havok_array_unowned_flag) == 0) \
			{ \
				g_havok_block_allocator->release_block(data, \
					(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(T), \
					k_havok_array_block_tag); \
			} \
		} \
	};

/* Declares an array that keeps track of its original stack block as it grows.
   Both capacities count elements. Allocation and release round the block size up to a multiple of 16 bytes.
   The derived destructor returns that block even if data now points elsewhere. */
#define HAVOK_STACK_ARRAY(name, base, T) \
	struct name : base \
	{ \
		T *stack_block; \
		long stack_capacity; \
		name(long capacity); \
		~name(); \
	};

HAVOK_OWNED_ARRAY(action_member_array, long)
HAVOK_STACK_ARRAY(s_havok_stack_word_array, action_member_array, long)

HAVOK_OWNED_ARRAY(s_havok_owned_pair_array, s_havok_overlap_pair)
HAVOK_STACK_ARRAY(s_havok_stack_pair_array, s_havok_owned_pair_array, s_havok_overlap_pair)

HAVOK_OWNED_ARRAY(s_havok_vectors, __m128)
HAVOK_STACK_ARRAY(s_havok_stack_vector_buffer, s_havok_vectors, __m128)

#endif
