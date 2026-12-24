// These temporary arrays use the allocator's stack for 4, 8 and 16 byte elements.
// They retain the original block even if the array grows into a separate buffer.
#ifndef HAVOK_STACK_ARRAYS_H
#define HAVOK_STACK_ARRAYS_H
#include "havok_referenced_objects.h"
#include <xmmintrin.h>

// If the stack lacks room, the allocator supplies an overflow block through slot 9.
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

// The high bit of the capacity tells the base destructor to leave the buffer alone.
#define ARRAY_30D740(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(0x80000000) {} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(T), 0x12); \
			} \
		} \
	};

// The derived destructor returns the original stack block even if data now points elsewhere.
#define STACK_ARRAY_30D740(name, base, T) \
	struct name : base \
	{ \
		T *stack_block; \
		long stack_capacity; \
		name(long capacity); \
		~name(); \
	};

struct s_havok_stack_pair_entry
{
	long first;
	long second;
};

ARRAY_30D740(action_member_array, long)
STACK_ARRAY_30D740(s_havok_stack_word_array, action_member_array, long)

ARRAY_30D740(s_havok_pairs, s_havok_stack_pair_entry)
STACK_ARRAY_30D740(s_havok_stack_pair_array, s_havok_pairs, s_havok_stack_pair_entry)

ARRAY_30D740(s_havok_vectors, __m128)
STACK_ARRAY_30D740(s_havok_stack_vector_buffer, s_havok_vectors, __m128)

#endif
