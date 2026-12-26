/* The physics hash table uses linear probing. Its first mask + 1 words hold keys,
   followed by the corresponding values in the same order. A zero key marks an empty slot. */

#ifndef HAVOK_HASH_TABLE_H
#define HAVOK_HASH_TABLE_H

/* The registry checks this flag before reading a value at a lookup or iteration index. */
struct s_havok_hash_index_validity
{
	bool value;

	s_havok_hash_index_validity(bool valid)
	{
		value = valid;
	}
};

/* The physics name registry maps object addresses to names.
   The table owns the block of keys and values. The registry frees the name strings. */
class c_havok_hash_table
{
public:
	unsigned long *slots;
	long entry_count;
	long mask; /* Capacity in slots minus one. */

	~c_havok_hash_table();

	/* A missing key returns mask + 1, one past the last key slot. */
	unsigned long find(unsigned long key) const;

	/* Supply the index of an occupied key slot. Removal decrements the count without checking the slot
	   and can move later entries in the same run to keep them reachable. */
	void havok_hash_table_remove_slot(unsigned long hole);

	/* First and next skip empty slots and return mask + 1 at the end. */
	int first() const;
	int next(int index) const;

	/* Tests only index <= mask. The caller supplies a nonnegative lookup or iteration result. */
	s_havok_hash_index_validity is_valid(int index) const;

	/* Read or replace the value at an occupied key slot. */
	unsigned long word_at(int index) const;
	void store_word_at(int index, unsigned long value);

	/* Insert or replace a nonzero key. A half-full table doubles before the lookup, even for a replacement. */
	void havok_hash_table_insert(unsigned long key, unsigned long value);

	/* Reinsert the entries in a new block. Capacity counts slots and must be a power of two. */
	void havok_hash_table_resize(int capacity);
};

#endif
