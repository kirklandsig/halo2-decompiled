/* The physics hash table stores keys and their corresponding values in the same order.
   The first mask + 1 words hold the keys. The values follow them.
   A lookup checks consecutive slots and wraps around at the end. This is linear probing.
   The search stops at the requested key or an empty slot, marked by a zero key. */

#ifndef PHYSLIB_HASH_TABLE_H
#define PHYSLIB_HASH_TABLE_H

/* The result of is_valid below. It is true if a lookup or iteration index stands for an entry.
   The physics name registry checks this flag before reading a value at such an index. */
struct s_physlib_hash_index_validity
{
	bool value;

	s_physlib_hash_index_validity(bool valid)
	{
		value = valid;
	}
};

/* The physics name registry maps object addresses to names.
   The table owns the block of keys and values. The registry frees the name strings. */
class c_physlib_hash_table
{
public:
	unsigned long *slots;
	long entry_count;
	long mask; /* Capacity in slots minus one. */

	~c_physlib_hash_table();

	/* Return the index of the key's slot, or mask + 1 if the key is absent.
	   This index for a missing key is one past the last key slot. */
	unsigned long find(unsigned long key) const;

	/* Remove the entry at the supplied index. The caller must supply an occupied key slot.
	   Removal decrements the count without checking the slot and can move later entries
	   in the same run to keep them reachable. */
	void physlib_hash_table_remove_slot(unsigned long hole);

	/* Return the index of the first occupied slot. next returns the index of the first
	   occupied slot after index. Both skip empty slots and return mask + 1 at the end. */
	int first() const;
	int next(int index) const;

	/* Return true if the lookup or iteration found an entry.
	   The caller supplies a nonnegative result. The only test is index <= mask. */
	s_physlib_hash_index_validity is_valid(int index) const;

	/* Read or replace the value of the key in an occupied slot. */
	unsigned long value_at(int index) const;
	void store_value_at(int index, unsigned long value);

	/* Insert a nonzero key and its value, or replace the value of an existing key.
	   A half-full table doubles before the lookup, even for a replacement. */
	void physlib_hash_table_insert(unsigned long key, unsigned long value);

	/* Reinsert the entries in a new block. Capacity counts slots and must be a power of two. */
	void physlib_hash_table_resize(int capacity);
};

#endif
