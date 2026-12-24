#ifndef STACK_ARRAY_30D740_H
#define STACK_ARRAY_30D740_H
// Havok (third-party physics library): arrays whose storage comes from the
// allocator's stack area, for elements of 4, 8 and 16 bytes (their
// constructors and destructors are in havok_stack_arrays.cpp).
#include "reference_counted_2d88a0.h"
#include <xmmintrin.h>

// a block from the top of the allocator's stack area, or from its slot 9 when
// the area is too small
inline void *stack_allocate_30d740(long size)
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

// Define a typed array that releases its buffer only when it owns it.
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

// Add the original stack buffer and its capacity to the growable array.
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

ARRAY_30D740(array_longs_30d740, long)
STACK_ARRAY_30D740(s_havok_stack_word_array, array_longs_30d740, long)


ARRAY_30D740(array_pairs_30d870, s_havok_stack_pair_entry)
STACK_ARRAY_30D740(s_havok_stack_pair_array, array_pairs_30d870, s_havok_stack_pair_entry)

ARRAY_30D740(array_vectors_30d9a0, __m128)
STACK_ARRAY_30D740(s_havok_stack_vector_buffer, array_vectors_30d9a0, __m128)

#endif
