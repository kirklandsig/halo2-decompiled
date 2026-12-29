// @flags /O2 /GL-
// The hash table stores all keys first, followed by their values in the same order.
// A zero key marks an empty slot. Iteration ends at mask + 1.

#include "physlib_hash_table.h"

#define k_physlib_hash_key_shift 4
#define k_physlib_hash_multiplier 0x9e3779b1

// Returns the index of the first occupied slot, or mask + 1 when the table is empty.
// @retail 0x2d9240
int c_physlib_hash_table::first() const
{
	int index;
	for (index = 0; index <= mask; index++)
	{
		if (slots[index] != 0)
		{
			break;
		}
	}
	return index;
}

// Returns the value of the key in a slot. It lies one table capacity beyond its key slot.
// @retail 0x2d9260
unsigned long c_physlib_hash_table::value_at(int index) const
{
	return slots[mask + index + 1];
}

// Replaces the value of the key in a slot.
// The name registry replaces a string here without changing the key or the entry count.
// @retail 0x2d9280
void c_physlib_hash_table::store_value_at(int index, unsigned long value)
{
	slots[mask + index + 1] = value;
}

// Returns the next occupied slot index after index, or mask + 1 at the end.
// @retail 0x2d92a0
int c_physlib_hash_table::next(int index) const
{
	for (index++; index <= mask; index++)
	{
		if (slots[index] != 0)
		{
			break;
		}
	}
	return index;
}

// Returns whether an index from a lookup or an iteration stands for an entry.
// @retail 0x2d92d0
s_physlib_hash_index_validity c_physlib_hash_table::is_valid(int index) const
{
	// Callers pass a lookup or iteration result. Only the end sentinel needs testing.
	return s_physlib_hash_index_validity(index <= mask);
}

// Adds a key with its value, or replaces the value of a key that is there already. Only a new key adds to the count.
// A half-full table doubles before the key search, even when the key already has a value.
// @retail 0x2d92f0
void c_physlib_hash_table::physlib_hash_table_insert(unsigned long key, unsigned long value)
{
	if (entry_count * 2 > mask)
	{
		physlib_hash_table_resize(mask * 2 + 2);
	}
	long index = (key >> k_physlib_hash_key_shift) * k_physlib_hash_multiplier & mask;
	for (; slots[index] != 0; index = (index + 1) & mask)
	{
		if (slots[index] == key)
		{
			break;
		}
	}
	entry_count += slots[index] != key;
	slots[index] = key;
	slots[mask + index + 1] = value;
}
