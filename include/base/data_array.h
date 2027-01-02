/* Defines the fixed-size record pools used for players, actors and object headers.
   Start with s_record_pool for the layout and s_record_pool_iterator for a walk over occupied slots.
   record_pool.h declares the calls that create a pool and allocate, look up and free its records.
   A datum index holds the slot number in the low 16 bits and a value called the salt in the high 16.
   A changed salt makes an old index fail lookup after the slot is reused.
   The second half of this file gives inline versions of operations from record_pool.cpp. */

#ifndef DATA_ARRAY_H
#define DATA_ARRAY_H

#include "base_definitions.h"
#include "record_pool.h"
#include "record_pool_slot.h"

#define DATA_ARRAY_SIGNATURE 0x64407440

enum { k_record_pool_name_capacity = 0x20 };

#define k_record_pool_index_mask 0xffff
#define k_record_pool_salt_shift 16
#define k_record_pool_word_shift 5
#define k_record_pool_bit_mask 31

/* The pool asks its allocator for a block in bytes and returns the block on disposal. */
class c_data_allocator
{
public:
	virtual void *allocate(long size) { return 0; }
	virtual void deallocate(void *block) { }
};

/* An allocator can supply the header, aligned slots and occupancy bitmap in one block.
   Every slot starts with its salt. Zero marks a free slot. */
struct s_record_pool
{
	char name[k_record_pool_name_capacity]; /* includes the terminating zero */
	long maximum_count;
	long size; /* bytes per slot, including the salt */
	byte alignment_bits; /* slot storage starts on a 2^alignment_bits byte boundary */
	byte valid; /* set by activation or adoption */
	word uses_external_storage : 1; /* caller supplies the records separately */
	word is_disconnected : 1; /* waiting for records */
	word allocated : 1; /* data_new or data_new_inlined */
	word initialize_to_bad : 1; /* fill free slots with 0xba except for the salt */
	word unknown2a : 12;
	dword signature;
	c_data_allocator *allocator;
	long free_search_start; /* the slot at this index can be occupied */
	long high_water_index; /* one past the last occupied slot, zero when empty */
	long actual_count; /* occupied slots */
	short next_salt; /* default salt for the next new record. Starts as the first two name bytes with the high bit set,
	                    goes up by one even when the caller supplies a salt and wraps from 0xfffe to 0x8000. */
	word unknown42;
	byte *data;
	dword *bitmap; /* one set bit per occupied slot */
};

/* A walk over the records in use. Set data to the pool and index to NONE before the first step.
   Each step writes the slot number to index and the slot number with its salt to datum_index. */
struct s_record_pool_iterator
{
	s_record_pool *data;
	long datum_index;
	long index;
};

/* A walk over a pool that also keeps the address of the current record (src/base/data_iterator.cpp). From data on
   it has the same fields as s_record_pool_iterator. */
struct s_data_datum_iterator
{
	byte *datum;
	s_record_pool *data;
	long datum_index;
	long index;
};

/* Clears the header and returns its block to the allocator if one was supplied. */
void data_dispose(s_record_pool *pool);

/* Sets up an inactive pool with aligned records and a cleared bitmap following the header. */
void record_pool_initialize_in_place(s_record_pool *pool, const char *name, long maximum_count,
	long size, long alignment_bits, c_data_allocator *allocator);

/* Sets up the header with the caller's bitmap but leaves the records disconnected.
   In both constructors size is the slot stride in bytes. */
void data_array_construct(s_record_pool *pool, const char *name, long maximum_count, long size,
	long alignment_bits, c_data_allocator *allocator, dword *bitmap);

/* Attaches maximum_count existing slots and marks the pool valid. Rebuilds occupancy from nonzero salts. */
void record_pool_adopt_records(s_record_pool *pool, long maximum_count, byte *elements);

/* Makes the pool valid, frees all slots and restarts the salt sequence. */
void record_pool_activate(s_record_pool *pool);

/* Claims the slot named by datum_index and returns that index. The caller must supply a nonzero salt
   in its high 16 bits. Also consumes the pool's next salt. Returns NONE for an occupied or out-of-range slot. */
long datum_new_at_index_with_salt(s_record_pool *pool, long datum_index);

/* Clears one slot and assigns the next salt without changing the bitmap or counts. */
void record_pool_clear_new_record(s_record_pool *pool, byte *datum);

/* Returns the slot without comparing salts, or null for a free or out-of-range index. */
byte *datum_get_absolute(s_record_pool *pool, long index);

/* Combines an in-range slot number with its current salt, even if free. NONE passes through. */
long index_to_datum_index(s_record_pool *pool, long index);

/* Returns the next occupied record. At the end returns null, sets index to maximum_count and clears
   datum_index to NONE. */
byte *record_pool_iterator_step(s_record_pool_iterator *iterator);

/* Advances to the next occupied record, saves its pointer in datum and returns true if it finds one.
   Returns false with datum null at the end. */
inline __declspec(noinline) bool data_datum_iterator_next(s_data_datum_iterator *iterator);

/* Returns the next occupied datum index, or NONE at the end. Pass NONE to start at the first record. */
long record_pool_next_used(s_record_pool *pool, long datum_index);

/* Allocates an inactive pool like data_new and returns null on allocation failure.
   This and the following functions repeat functions from record_pool.cpp for callers in which
   the original's code has them written out in place of a call. */
static inline s_record_pool *data_new_inlined(const char *name, long maximum_count, long size,
	long alignment_bits, c_data_allocator *allocator)
{
	long bitmap_size = ((maximum_count + k_record_pool_bit_mask) >> k_record_pool_word_shift) * (long)sizeof(dword);
	s_record_pool *data = (s_record_pool *)allocator->allocate(
		sizeof(s_record_pool) + maximum_count * size + bitmap_size + (1 << alignment_bits) - 1);

	if (data)
	{
		record_pool_initialize_in_place(data, name, maximum_count, size, alignment_bits, allocator);
		data->allocated = 1;
	}
	return data;
}

/* Returns the first occupied slot at or after index, or NONE for a negative start or no match. */
static inline long data_next_absolute_index_inlined(s_record_pool *data, long index)
{
	long result = NONE;

	if (index >= 0)
	{
		for (; index < data->high_water_index; index++)
		{
			if (data->bitmap[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
			{
				result = index;
				break;
			}
		}
	}

	return result;
}

/* Returns the next occupied record or null at the end, as record_pool_iterator_step does.
   At the end, sets index to maximum_count and datum_index to NONE. The bitmap search is written out. */
static inline byte *data_iterator_next_inlined(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_next_absolute_index_inlined(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_record_pool_slot *)result)->salt << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* Returns the next occupied record or null at the end, as record_pool_iterator_step does.
   At the end, sets index to maximum_count and datum_index to NONE. Calls record_pool_get_next_used_index
   to search the bitmap. */
static inline byte *data_iterator_next_calling(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = record_pool_get_next_used_index(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_record_pool_slot *)result)->salt << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* Returns the record for a datum index, or null for NONE, an invalid slot or a stale salt. */
static inline byte *datum_get_inlined(s_record_pool *data, long datum_index)
{
	byte *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & k_record_pool_index_mask;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;
			short salt = ((s_record_pool_slot *)datum)->salt;

			if (salt != 0 && salt == (datum_index >> k_record_pool_salt_shift))
			{
				result = datum;
			}
		}
	}

	return result;
}

/* Returns the record at a slot number without comparing salts, as datum_get_absolute does.
   Returns null for a free or out-of-range slot. */
static inline byte *datum_get_absolute_inlined(s_record_pool *data, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		byte *datum = data->data + data->size * index;

		if (((s_record_pool_slot *)datum)->salt != 0)
		{
			result = datum;
		}
	}

	return result;
}

/* Combines an in-range slot number with its current salt to form a datum index.
   Like index_to_datum_index, it does not check occupancy. NONE passes through. */
static inline long data_datum_index(s_record_pool *array, long index)
{
	long datum = NONE;
	if (index != NONE)
		datum = (RECORD_POOL_SLOT_AT(array, index)->salt << k_record_pool_salt_shift) | index;
	return datum;
}

/* Finds the first occupied slot at or after index, or NONE. Tests the bound in a different order
   from record_pool_get_next_used_index to match the original. */
static inline long data_find_index(s_record_pool *array, long index)
{
	long result = NONE;
	if (index >= 0 && index < array->high_water_index)
	{
		do
		{
			if (array->bitmap[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
			{
				result = index;
				break;
			}
			index++;
		} while (index < array->high_water_index);
	}
	return result;
}

#endif
