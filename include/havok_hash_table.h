#ifndef HASH_TABLE_2D9240_H
#define HASH_TABLE_2D9240_H
// Havok (third-party physics library): an open-addressing table of keys
// followed by their values; an empty key slot holds 0.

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
	unsigned long find(unsigned long key) const;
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
