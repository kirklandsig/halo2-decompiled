#ifndef HAVOK_PAIR_DISPATCH_H
#define HAVOK_PAIR_DISPATCH_H
// Havok (third-party physics library): a table of 64 slots that all start out
// pointing at the empty object it keeps after them (0x372a40 builds it); its
// blocks come from the allocator with tag 0x22.
#include "pair_island_recorder.h"

void __cdecl havok_pair_dispatch_table_free(void *block);

// the empty object kept after the slots
struct s_havok_null_pair_listener : c_havok_broadphase_pair_listener
{
	virtual void slot_1(void const *) {}
	virtual void slot_2(void const *) {}
};

class c_havok_pair_dispatch_table
{
public:
	void *slots[8][8];
	s_havok_null_pair_listener empty;

	enum allocation_category { block_category = 0x22 };
	static void *operator new(unsigned int size, allocation_category category = block_category)
	{
		return g_havok_block_allocator->allocate_block(size, category);
	}
	static void operator delete(void *block, unsigned int size)
	{
		g_havok_block_allocator->release_block(block, size, 0x22);
	}
	static void __cdecl operator delete(void *block, allocation_category)
	{
		havok_pair_dispatch_table_free(block);
	}

	c_havok_pair_dispatch_table();
	~c_havok_pair_dispatch_table();
	void havok_broadphase_set_pair_listener(int index, void *value)
	{
		slots[index >> 3][index & 7] = value;
	}
};

typedef char assert_slot_table_allocation[sizeof(c_havok_pair_dispatch_table) == 0x104 ? 1 : -1];
typedef c_havok_pair_dispatch_table c_havok_pair_listener_table;
#endif
