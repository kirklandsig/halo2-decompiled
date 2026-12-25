// @flags /O2 /Ob1 /Gr
/* The record pool: a fixed number of records of one size, which are allocated and freed one at a time. A
   record starts with its salt, which is 0 while it is free. A datum index holds the salt in the upper half and
   the record's index in the lower, so lookup rejects an old index when the salt changes. */
#include "base_definitions.h"
#include "data_array.h"
#include <string.h>
#include "record_pool.h"

// Allocates a pool with its records and used bits in one block. The records start at a multiple of
// 1 << alignment_bits. The pool is not valid until record_pool_activate is called.
// @retail 0x16b570
s_record_pool *data_new(const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator)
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

// Sets up a pool in memory whose records and used bits follow its header.
// @retail 0x16b5f0
void record_pool_initialize_in_place(s_record_pool *data, const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator)
{
	long alignment_mask = (1 << alignment_bits) - 1;
	byte *elements = (byte *)(((dword)data + sizeof(s_record_pool) + alignment_mask) & ~alignment_mask);

	data_array_construct(data, name, maximum_count, size, alignment_bits, allocator, (dword *)(elements + maximum_count * size));
	data->uses_external_storage = 0;
	data->is_disconnected = 0;
	data->data = elements;
	memset(data->bitmap, 0, ((maximum_count + 31) >> 5) * 4);
}

// Sets up the header of a pool that has no records yet. The name keeps at most 31 characters.
// @retail 0x16b650
void data_array_construct(s_record_pool *data, const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator, dword *bitmap)
{
	memset(data, 0, sizeof(s_record_pool));
	strncpy(data->name, name, 0x20);
	data->uses_external_storage = 1;
	data->is_disconnected = 1;
	data->name[0x1f] = 0;
	data->maximum_count = maximum_count;
	data->size = size;
	data->alignment_bits = (byte)alignment_bits;
	data->data = 0;
	data->valid = 0;
	data->signature = DATA_ARRAY_SIGNATURE;
	data->bitmap = bitmap;
	data->allocator = allocator;
}

// Makes a pool use an existing array of records. The records whose salt is not 0 count as in use, and the
// used bits, the count and the first free index are set from them.
// @retail 0x16b6b0
void record_pool_adopt_records(s_record_pool *data, long maximum_count, byte *elements)
{
	long index = 0;

	data->is_disconnected = 0;
	data->maximum_count = maximum_count;
	data->data = elements;
	data->valid = 1;
	data->high_water_index = 0;
	data->actual_count = 0;
	data->first_free_index = maximum_count;
	strncpy((char *)&data->next_salt, data->name, 2);
	data->next_salt |= 0x8000;

	for (; index < data->maximum_count; index++)
	{
		byte *datum = data->data + data->size * index;
		bool used = *(short *)datum != 0;

		if (TEST_FIELD_BIT(data->initialize_to_bad) && !used)
		{
			memset(datum, 0xba, data->size);
			*(short *)datum = 0;
		}

		if (used)
		{
			data->bitmap[index >> 5] |= 1 << (index & 0x1f);
		}
		else
		{
			data->bitmap[index >> 5] &= ~(1 << (index & 0x1f));
		}

		if (used)
		{
			data->high_water_index = index + 1;
			data->actual_count++;
		}
		else if (index < data->first_free_index)
		{
			data->first_free_index = index;
		}
	}
}

// Marks a pool as valid and frees all its records.
// @retail 0x16b790
void record_pool_activate(s_record_pool *data)
{
	data->valid = 1;
	record_pool_release_all(data);
}

// Frees all records at once. The salts start again from the first two letters of the pool's name with the top
// bit set.
// @retail 0x16b7a0
void record_pool_release_all(s_record_pool *data)
{
	long index;

	data->high_water_index = 0;
	data->actual_count = 0;
	data->first_free_index = 0;
	strncpy((char *)&data->next_salt, data->name, 2);
	data->next_salt |= 0x8000;

	if (TEST_FIELD_BIT(data->initialize_to_bad))
	{
		memset(data->data, 0xba, data->size * data->maximum_count);
	}

	for (index = 0; index < data->maximum_count; index++)
	{
		*(short *)(data->data + data->size * index) = 0;
	}

	memset(data->bitmap, 0, ((data->maximum_count + 31) >> 5) * 4);
}

// Allocates the first free record, clears it and returns its datum index, or -1 if the pool is full.
// @retail 0x16b840
long record_pool_allocate(s_record_pool *data)
{
	long new_datum_handle = NONE;
	long index = data->first_free_index;
	long high_water = data->high_water_index;
	long new_index = NONE;

	for (; index < data->high_water_index; index++)
	{
		if (!(data->bitmap[index >> 5] & (1 << (index & 0x1f))))
		{
			new_index = index;
			break;
		}
	}

	if (new_index == NONE)
	{
		if (high_water < data->maximum_count)
		{
			new_index = high_water;
		}
	}

	if (new_index != NONE)
	{
		byte *datum = data->data + data->size * new_index;

		data->bitmap[new_index >> 5] |= 1 << (new_index & 0x1f);
		data->actual_count++;
		data->first_free_index = new_index + 1;
		if (data->high_water_index <= new_index)
		{
			data->high_water_index = new_index + 1;
		}

		memset(datum, 0, data->size);
		*(word *)datum = data->next_salt;
		data->next_salt++;
		if (data->next_salt == -1)
		{
			data->next_salt = 0x8000;
		}

		new_datum_handle = (*(short *)datum << 16) | new_index;
	}

	return new_datum_handle;
}

// Allocates the record at the given datum index. This consumes the pool's next salt even though
// the supplied salt replaces it. Returns -1 if the record is in use or outside the pool.
// @retail 0x16b910
long datum_new_at_index_with_salt(s_record_pool *data, long datum_index)
{
	long index = datum_index & 0xffff;
	short salt = (short)(datum_index >> 16);
	byte *datum;

	if (index < 0 || index >= data->maximum_count)
	{
		return NONE;
	}

	datum = data->data + data->size * index;
	if (*(short *)datum == 0)
	{
		data->bitmap[index >> 5] |= 1 << (index & 0x1f);
		data->actual_count++;
		if (index >= data->high_water_index)
		{
			data->high_water_index = index + 1;
		}

		record_pool_clear_new_record(data, datum);
		*(short *)datum = salt;
		return (salt << 16) | index;
	}

	return NONE;
}

// Allocates the record at a given index and returns its datum index, or -1 if it is in use or outside the
// pool.
// @retail 0x16b990
long record_pool_allocate_at_index(s_record_pool *data, long index)
{
	byte *datum;

	if (index < 0 || index >= data->maximum_count)
	{
		return NONE;
	}

	datum = data->data + data->size * index;
	if (*(short *)datum == 0)
	{
		data->bitmap[index >> 5] |= 1 << (index & 0x1f);
		data->actual_count++;
		if (index >= data->high_water_index)
		{
			data->high_water_index = index + 1;
		}

		record_pool_clear_new_record(data, datum);
		return (*(short *)datum << 16) | index;
	}

	return NONE;
}

// Clears a record and gives it the pool's next salt. The salts go from 0x8000 to 0xfffe and start again.
// @retail 0x16ba00
void record_pool_clear_new_record(s_record_pool *data, byte *datum)
{
	memset(datum, 0, data->size);
	*(word *)datum = data->next_salt;
	data->next_salt++;
	if (data->next_salt == -1)
	{
		data->next_salt = 0x8000;
	}
}

// Frees a record without checking its salt. If it had the highest occupied index, high_water_index
// drops to one past the highest remaining record, or zero for an empty pool.
// @retail 0x16ba40
void record_pool_release(s_record_pool *data, long datum_index)
{
	long index = datum_index & 0xffff;
	byte *datum = data->data + data->size * index;

	if (TEST_FIELD_BIT(data->initialize_to_bad))
	{
		memset(datum, 0xba, data->size);
	}

	data->bitmap[index >> 5] &= ~(1 << (index & 0x1f));
	*(short *)datum = 0;
	if (index < data->first_free_index)
	{
		data->first_free_index = index;
	}

	if (index + 1 == data->high_water_index)
	{
		do
		{
			datum -= data->size;
			data->high_water_index--;
		}
		while (data->high_water_index > 0 && *(short *)datum == 0);
	}

	data->actual_count--;
}

// Gets the record of a datum index, or null if the index is -1 or the record has another salt or is free.
// @retail 0x16bae0
byte *record_pool_lookup(s_record_pool *data, long datum_index)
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

// Gets the record at an index, or null if it is free or outside the used part of the pool.
// @retail 0x16bb20
byte *datum_get_absolute(s_record_pool *data, long index)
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

// Makes the datum index of the record at an index. It does not check that the record is in use.
// @retail 0x16bb50
long index_to_datum_index(s_record_pool *data, long index)
{
	long result = NONE;

	if (index != NONE)
	{
		result = (*(short *)(data->data + data->size * index) << 16) | index;
	}

	return result;
}

// Moves an iterator to the next record in use and returns it, or null after the last one.
// @retail 0x16bb70
byte *record_pool_iterator_step(s_record_pool_iterator *iterator)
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

// Returns the datum index of the next record in use after the given one, or the first one for -1. Returns -1
// after the last one.
// @retail 0x16bbc0
long record_pool_next_used(s_record_pool *data, long datum_index)
{
	long start;
	long index;
	long result;

	if (datum_index == NONE)
	{
		start = 0;
	}
	else
	{
		start = (datum_index & 0xffff) + 1;
	}

	index = record_pool_get_next_used_index(data, start);
	result = NONE;
	if (index != NONE)
	{
		result = (*(short *)(data->data + data->size * index) << 16) | index;
	}

	return result;
}

// Returns the first index in use at or after the given one, or -1.
// @retail 0x16bc00
long record_pool_get_next_used_index(s_record_pool *data, long index)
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
