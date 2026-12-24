// The physics hash table uses linear probing. Its first mask + 1 words hold keys,
// followed by the corresponding values in the same order. A zero key marks an empty slot.
#ifndef HAVOK_HASH_TABLE_H
#define HAVOK_HASH_TABLE_H

struct s_havok_hash_index_validity
{
	bool value;

	s_havok_hash_index_validity(bool value_)
	{
		value = value_;
	}
};

class c_havok_hash_table
{
public:
	unsigned long *slots;
	long entry_count;
	long mask;

	~c_havok_hash_table();

	// A missing key returns mask + 1, one past the last key slot.
	unsigned long find(unsigned long key) const;

	// Removal can move later entries in the same run to keep them reachable.
	void havok_hash_table_remove_slot(unsigned long hole);
	int first() const;
	unsigned long word_at(int index) const;
	void store_word_at(int index, unsigned long value);
	int next(int index) const;
	s_havok_hash_index_validity is_valid(int index) const;
	void havok_hash_table_insert(unsigned long key, unsigned long value);
	void havok_hash_table_resize(int capacity);
};

#endif
