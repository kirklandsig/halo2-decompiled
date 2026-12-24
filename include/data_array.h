/* The record pool (src/record_pool.cpp): a fixed number of records of one size, found by datum index.
   Players, actors, props and object headers, among others, are kept in such pools.
   A datum index has the record's 16-bit salt in the upper half and its index in the lower. Every record
   starts with its salt, which is 0 while the record is free. */

#ifndef DATA_ARRAY_H
#define DATA_ARRAY_H

#include "base_definitions.h"

#define DATA_ARRAY_SIGNATURE 0x64407440

/* where a pool gets its memory from and gives it back to */
class c_data_allocator
{
public:
	virtual void *allocate(long size) { return 0; }
	virtual void deallocate(void *block) { }
};

/* The header of a pool. The records and the bitmap, with one bit per slot to mark use, follow it unless
   uses_external_storage is set. The records start at a multiple of 1 << alignment_bits. valid is set once the
   pool may be used. No record at or above high_water_index is in use, and the search for a free one starts at
   first_free_index. The first salt comes from the first two bytes of the pool name with the high bit set.
   next_salt wraps from 0xfffe to 0x8000. With initialize_to_bad set, free records contain 0xba
   except for their zero salt. */
struct s_record_pool
{
	char name[0x20];
	long maximum_count;
	long size;
	byte alignment_bits;
	byte valid;
	word uses_external_storage : 1;
	word is_disconnected : 1;
	word allocated : 1;
	word initialize_to_bad : 1;
	word unknown2a : 12;
	dword signature;
	c_data_allocator *allocator;
	long first_free_index;
	long high_water_index;
	long actual_count;
	short next_salt;
	word unknown42;
	byte *data;
	dword *bitmap;
};

/* A walk over the records in use. The caller sets data, and index and datum_index to NONE, before the first
   step. */
struct s_record_pool_iterator
{
	s_record_pool *data;
	long datum_index;
	long index;
};

s_record_pool *data_new(const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator);
void data_dispose(s_record_pool *data);
void record_pool_initialize_in_place(s_record_pool *data, const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator);
void data_array_construct(s_record_pool *data, const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator, dword *bitmap);
void record_pool_adopt_records(s_record_pool *data, long maximum_count, byte *elements);
void record_pool_activate(s_record_pool *data);
void record_pool_release_all(s_record_pool *data);
long record_pool_allocate(s_record_pool *data);
long datum_new_at_index_with_salt(s_record_pool *data, long datum_index);
long record_pool_allocate_at_index(s_record_pool *data, long index);
void record_pool_clear_new_record(s_record_pool *data, byte *datum);
void record_pool_release(s_record_pool *data, long datum_index);
byte *record_pool_lookup(s_record_pool *data, long datum_index);
byte *datum_get_absolute(s_record_pool *data, long index);
long index_to_datum_index(s_record_pool *data, long index);
byte *record_pool_iterator_step(s_record_pool_iterator *iterator);

/* A walk over a pool that also keeps the address of the current record (src/data_iterator.cpp). From data on
   it has the same fields as s_record_pool_iterator. */
struct s_data_datum_iterator
{
	byte *datum;
	s_record_pool *data;
	long datum_index;
	long index;
};

inline __declspec(noinline) bool data_datum_iterator_next(s_data_datum_iterator *iterator);
long record_pool_next_used(s_record_pool *data, long datum_index);
long record_pool_get_next_used_index(s_record_pool *data, long index);

/* The functions from here on repeat functions of record_pool.cpp, for callers in which the original's code
   has them written out in place of a call. This one is data_new. */
static inline s_record_pool *data_new_inlined(const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator)
{
	long bitmap_size = ((maximum_count + 31) >> 5) * 4;
	s_record_pool *data = (s_record_pool *)allocator->allocate(sizeof(s_record_pool) + maximum_count * size + bitmap_size + (1 << alignment_bits) - 1);

	if (data)
	{
		record_pool_initialize_in_place(data, name, maximum_count, size, alignment_bits, allocator);
		data->allocated = 1;
	}
	return data;
}

/* record_pool_get_next_used_index: the first index in use at or after the given one, or NONE */
static inline long data_next_absolute_index_inlined(s_record_pool *data, long index)
{
	long result = NONE;

	if (index >= 0)
	{
		for (; index < data->high_water_index; index++)
		{
			if (data->bitmap[index >> 5] & (1 << (index & 0x1f)))
			{
				result = index;
				break;
			}
		}
	}

	return result;
}

/* record_pool_iterator_step with the search written out too */
static inline byte *data_iterator_next_inlined(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_next_absolute_index_inlined(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* record_pool_iterator_step with a call for the search */
static inline byte *data_iterator_next_calling(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = record_pool_get_next_used_index(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* record_pool_lookup: the record of a datum index, or null if it is free or has another salt */
static inline byte *datum_get_inlined(s_record_pool *data, long datum_index)
{
	byte *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & 0xffff;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;
			short salt = *(short *)datum;

			if (salt != 0 && salt == (datum_index >> 16))
			{
				result = datum;
			}
		}
	}

	return result;
}

/* datum_get_absolute: the record at an index, or null if it is free */
static inline byte *datum_get_absolute_inlined(s_record_pool *data, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		byte *datum = data->data + data->size * index;

		if (*(short *)datum != 0)
		{
			result = datum;
		}
	}

	return result;
}

/* index_to_datum_index: the datum index of the record at an index, which is not checked to be in use */
static inline long data_datum_index(s_record_pool *array, long index)
{
	long datum = NONE;
	if (index != NONE)
		datum = (((short *)(array->data + array->size * index))[0] << 16) | index;
	return datum;
}

/* record_pool_get_next_used_index again, with the bound tested in another order to match the original */
static inline long data_find_index(s_record_pool *array, long index)
{
	long result = NONE;
	if (index >= 0 && index < array->high_water_index)
	{
		do
		{
			if (array->bitmap[index >> 5] & (1 << (index & 0x1f)))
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