// @flags /O2 /GL-
// The hash table allocates and releases its keys and values as a single block.

#include "physics_allocator.h"
#include "havok_referenced_objects.h"
#include "havok_hash_table.h"
#include "havok_memory_fill.h"

// Each slot takes one key word and one value word.
// The block holds all the keys first, then the values in the same order.
#define k_havok_hash_slot_bytes 8

// @retail 0x2d94b0
c_havok_hash_table::~c_havok_hash_table()
{
	havok_allocator()->release(slots, (mask + 1) * k_havok_hash_slot_bytes, k_havok_array_block_tag);
}

// Resizes the hash table and reinserts its entries because the new mask may change each key's home slot.
// Capacity must be a power of two.
// @retail 0x2d94d0
void c_havok_hash_table::havok_hash_table_resize(int capacity)
{
	unsigned long *old_slots = slots;
	int old_capacity = mask + 1;
	slots = (unsigned long *)g_havok_block_allocator->allocate_block(
		capacity * k_havok_hash_slot_bytes, k_havok_array_block_tag);
	// Only the key half needs clearing. An empty slot's value is never read.
	havok_memory_fill_bytes(slots, 0, capacity * sizeof(unsigned long));
	entry_count = 0;
	mask = capacity - 1;
	for (int i = 0; i < old_capacity; i++)
	{
		if (old_slots[i] != 0)
		{
			havok_hash_table_insert(old_slots[i], old_slots[old_capacity + i]);
		}
	}
	g_havok_block_allocator->release_block(old_slots, old_capacity * k_havok_hash_slot_bytes, k_havok_array_block_tag);
}
