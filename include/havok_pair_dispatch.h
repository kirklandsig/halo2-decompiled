/* The broad phase selects a listener for each ordered pair of collidable kinds.
   All 64 slots initially point to the same listener, which ignores additions and removals. */

#ifndef HAVOK_PAIR_DISPATCH_H
#define HAVOK_PAIR_DISPATCH_H

#include "pair_island_recorder.h"
#include "layout_checks.h"

enum
{
	k_havok_broadphase_kind_bits = 3,
	k_havok_broadphase_kind_count = 1 << k_havok_broadphase_kind_bits,
	k_havok_broadphase_kind_mask = k_havok_broadphase_kind_count - 1
};

/* Release the table block to the allocator if construction fails. */
void __cdecl havok_pair_dispatch_table_free(void *block);

/* The default listener ignores both the start and the end of an overlap. */
struct s_havok_null_pair_listener : c_havok_broadphase_pair_listener
{
	virtual void pair_added(void const *) {}
	virtual void pair_removed(void const *) {}
};

/* The world selects a listener by the kinds of the first and second endpoints, in that order. */
class c_havok_pair_dispatch_table
{
public:
	void *slots[k_havok_broadphase_kind_count][k_havok_broadphase_kind_count];
	s_havok_null_pair_listener empty;

	enum allocation_category { block_category = 0x22 };
	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		return g_havok_block_allocator->allocate_block(size, category);
	}
	static void operator delete(void *block, unsigned int size)
	{
		g_havok_block_allocator->release_block(block, size, block_category);
	}
	static void __cdecl operator delete(void *block, allocation_category)
	{
		havok_pair_dispatch_table_free(block);
	}

	c_havok_pair_dispatch_table();
	~c_havok_pair_dispatch_table();

	/* Set the listener for an ordered pair of collidable kinds.
	   The index ranges from 0 to 63. Bits 3 to 5 hold the first kind and bits 0 to 2 hold the second. */
	void havok_broadphase_set_pair_listener(int index, void *listener)
	{
		slots[index >> k_havok_broadphase_kind_bits][index & k_havok_broadphase_kind_mask] = listener;
	}
};

CHECK_SIZE(c_havok_pair_dispatch_table, 0x104);
typedef c_havok_pair_dispatch_table c_havok_pair_listener_table;

#endif
