// @flags /O2 /GL-
// Finds keys in the hash table and removes them.
// A lookup scans consecutive slots and wraps at the end of the table.
// The first empty slot ends the search with a result of mask + 1. A removal must therefore leave no empty slot
// between a key and the slot where its lookup starts, and moves later keys of the run into the gap.

#include "physlib_hash_table.h"

#define k_physlib_hash_key_shift 4
#define k_physlib_hash_multiplier 0x9e3779b1

// Returns the index of the key's slot, or mask + 1 if the key is absent.
// @retail 0x2d9370
unsigned long c_physlib_hash_table::find(unsigned long key) const
{
	for (unsigned long index = (key >> k_physlib_hash_key_shift) * k_physlib_hash_multiplier & mask;
		slots[index] != 0; index = (index + 1) & mask)
	{
		if (slots[index] == key)
		{
			return index;
		}
	}
	return mask + 1;
}

// Removes the entry in slot hole and repairs the run of occupied slots around it.
// Move a later key and its value into the gap if a lookup would cross the gap to reach that key.
// The start of the run determines how to compare slots when the run wraps around.
// @retail 0x2d93b0
void c_physlib_hash_table::physlib_hash_table_remove_slot(unsigned long hole)
{
	entry_count--;
	slots[hole] = 0;
	unsigned long start = (hole + mask) & mask;
	while (slots[start] != 0)
	{
		start = (start + mask) & mask;
	}
	start = (start + 1) & mask;
	for (unsigned long index = (hole + 1) & mask; slots[index] != 0; index = (index + 1) & mask)
	{
		unsigned long const key = slots[index];
		unsigned long const home = (key >> k_physlib_hash_key_shift) * k_physlib_hash_multiplier & mask;
		// Leave the key in place if its probe sequence reaches index before the hole.
		if ((index >= start && home > hole) ||
			(index < hole && (home > hole || home <= index)) ||
			(home > hole && home < start))
		{
			continue;
		}
		slots[hole] = key;
		slots[mask + 1 + hole] = slots[mask + 1 + index];
		slots[index] = 0;
		hole = index;
	}
}
