// @flags /O2 /GL-
// The hash table allocates and releases its keys and values as a single block.

#include "physics_allocator.h"
#include "physlib_referenced_objects.h"
#include "physlib_hash_table.h"
#include "physlib_memory_fill.h"

// Each slot takes one key word and one value word.
// The block holds all the keys first, then the values in the same order.
#define k_physlib_hash_slot_bytes 8

// @retail 0x2d94b0
c_physlib_hash_table::~c_physlib_hash_table()
{
	physlib_allocator()->release(slots, (mask + 1) * k_physlib_hash_slot_bytes, k_physlib_array_block_tag);
}

// Resizes the hash table and reinserts its entries because the new mask may change each key's home slot.
// Capacity must be a power of two.
// @retail 0x2d94d0
void c_physlib_hash_table::physlib_hash_table_resize(int capacity)
{
	unsigned long *old_slots = slots;
	int old_capacity = mask + 1;
	slots = (unsigned long *)g_physlib_block_allocator->allocate_block(
		capacity * k_physlib_hash_slot_bytes, k_physlib_array_block_tag);
	// Only the key half needs clearing. An empty slot's value is never read.
	physlib_memory_fill_bytes(slots, 0, capacity * sizeof(unsigned long));
	entry_count = 0;
	mask = capacity - 1;
	for (int i = 0; i < old_capacity; i++)
	{
		if (old_slots[i] != 0)
		{
			physlib_hash_table_insert(old_slots[i], old_slots[old_capacity + i]);
		}
	}
	g_physlib_block_allocator->release_block(old_slots, old_capacity * k_physlib_hash_slot_bytes,
		k_physlib_array_block_tag);
}
