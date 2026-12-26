// @flags /O2 /GL-
// The hash table stores all keys first, followed by their values in the same order.
// A zero key marks an empty slot. Iteration ends at mask + 1.

#include "havok_hash_table.h"

#define k_havok_hash_key_shift 4
#define k_havok_hash_multiplier 0x9e3779b1

// Returns the index of the first occupied slot, or mask + 1 when the table is empty.
// @retail 0x2d9240
int c_havok_hash_table::first() const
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

// Reads the value stored for the slot at index.
// @retail 0x2d9260
unsigned long c_havok_hash_table::word_at(int index) const
{
	return slots[mask + index + 1];
}

// Writes the value stored for the slot at index.
// @retail 0x2d9280
void c_havok_hash_table::store_word_at(int index, unsigned long value)
{
	slots[mask + index + 1] = value;
}

// Returns the next occupied slot index after index, or mask + 1 at the end.
// @retail 0x2d92a0
int c_havok_hash_table::next(int index) const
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

// @retail 0x2d92d0
s_havok_hash_index_validity c_havok_hash_table::is_valid(int index) const
{
	return s_havok_hash_index_validity(index <= mask);
}

// A half-full table doubles before the key search, even when the key already has a value.
// @retail 0x2d92f0
void c_havok_hash_table::havok_hash_table_insert(unsigned long key, unsigned long value)
{
	if (entry_count * 2 > mask)
	{
		havok_hash_table_resize(mask * 2 + 2);
	}
	long index = (key >> k_havok_hash_key_shift) * k_havok_hash_multiplier & mask;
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
