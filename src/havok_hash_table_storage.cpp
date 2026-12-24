// @flags /O2 /GL-
// The hash table allocates and releases its keys and values as a single block.

#include "physics_allocator.h"
#include "havok_referenced_objects.h"
#include "havok_hash_table.h"

void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size);

// @retail 0x2d94b0
c_havok_hash_table::~c_havok_hash_table()
{
	havok_allocator()->release(slots, (mask + 1) * 8, 0x12);
}

// Capacity must be a power of two. Reinsert each key because the new mask changes its home slot.
// @retail 0x2d94d0
void c_havok_hash_table::havok_hash_table_resize(int capacity)
{
	unsigned long *old_slots = slots;
	int old_capacity = mask + 1;
	slots = (unsigned long *)g_havok_block_allocator->allocate_block(capacity * 8, 0x12);
	havok_memory_fill_bytes(slots, 0, capacity * 4);
	entry_count = 0;
	mask = capacity - 1;
	for (int i = 0; i < old_capacity; i++)
	{
		if (old_slots[i] != 0)
		{
			havok_hash_table_insert(old_slots[i], old_slots[old_capacity + i]);
		}
	}
	g_havok_block_allocator->release_block(old_slots, old_capacity * 8, 0x12);
}
