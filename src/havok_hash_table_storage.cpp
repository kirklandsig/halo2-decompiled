// @flags /O2 /GL-
// Havok (third-party physics library): giving an open-addressing table's
// keys and values back to the allocator.
#include "physics_allocator.h"
#include "reference_counted_2d88a0.h"
#include "hash_table_2d9240.h"

void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size);

// Maps nonzero keys to values and supports insertion, lookup, removal and iteration.
// @retail 0x2d94b0
c_havok_hash_table::~c_havok_hash_table()
{
	havok_allocator()->release(slots, (mask + 1) * 8, 0x12);
}

// moves the table into new storage of capacity slots (a power of two),
// adding each key again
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
