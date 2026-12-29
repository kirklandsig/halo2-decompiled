// @flags /O2 /Ob1 /Gr
/* A record pool holds a fixed number of records of one size, which are allocated and freed one at a time.
   A record starts with its salt, which is 0 while it is free. A datum index holds the salt in the upper half and
   the record's index in the lower, so lookup rejects an old index when the salt changes.
   A new pool comes from data_new and is ready after record_pool_activate. A pool over an existing array of
   records comes from data_array_construct and is ready after record_pool_adopt_records. */
#include "data_array.h"
#include "record_pool_slot.h"
#include <string.h>

enum
{
	/* 0xffff as signed short; incrementing past 0xfffe wraps next_salt to k_datum_salt_high_bit. */
	k_datum_salt_wrap = -1,
	k_record_pool_free_fill_byte = 0xba
};

#define k_datum_salt_high_bit 0x8000

#define POOL_BITMAP_BYTES(count) ((((count) + k_record_pool_bit_mask) >> k_record_pool_word_shift) * (long)sizeof(dword))

// Allocates a pool with its records and used bits in one block. The records start at a multiple of
// 1 << alignment_bits. The new pool starts invalid, with its records still uninitialized.
// @retail 0x16b570
s_record_pool *data_new(const char *name, long maximum_count, long size,
	long alignment_bits, c_data_allocator *allocator)
{
	long bitmap_size = POOL_BITMAP_BYTES(maximum_count);
	s_record_pool *pool = (s_record_pool *)allocator->allocate(
		sizeof(s_record_pool) + maximum_count * size + bitmap_size + (1 << alignment_bits) - 1);

	if (pool)
	{
		record_pool_initialize_in_place(pool, name, maximum_count, size, alignment_bits, allocator);
		pool->allocated = 1;
	}

	return pool;
}

// Sets up a pool in memory whose records and used bits follow its header.
// @retail 0x16b5f0
void record_pool_initialize_in_place(s_record_pool *pool, const char *name, long maximum_count, long size,
	long alignment_bits, c_data_allocator *allocator)
{
	long alignment_mask = (1 << alignment_bits) - 1;
	byte *elements = (byte *)(((dword)pool + sizeof(s_record_pool) + alignment_mask) & ~alignment_mask);

	data_array_construct(pool, name, maximum_count, size, alignment_bits, allocator, (dword *)(elements + maximum_count * size));
	pool->uses_external_storage = 0;
	pool->is_disconnected = 0;
	pool->data = elements;
	memset(pool->bitmap, 0, POOL_BITMAP_BYTES(maximum_count));
}

// Sets up the header of a pool that has no records yet. The name keeps at most 31 characters.
// @retail 0x16b650
void data_array_construct(s_record_pool *pool, const char *name, long maximum_count, long size,
	long alignment_bits, c_data_allocator *allocator, dword *bitmap)
{
	memset(pool, 0, sizeof(s_record_pool));
	strncpy(pool->name, name, sizeof(pool->name));
	pool->uses_external_storage = 1;
	pool->is_disconnected = 1;
	pool->name[sizeof(pool->name) - 1] = 0;
	pool->maximum_count = maximum_count;
	pool->size = size;
	pool->alignment_bits = (byte)alignment_bits;
	pool->data = 0;
	pool->valid = 0;
	pool->signature = DATA_ARRAY_SIGNATURE;
	pool->bitmap = bitmap;
	pool->allocator = allocator;
}

// Makes a pool use an existing array of records. The records whose salt is not 0 count as in use, and the
// used bits, the count and the first free index are set from them. initialize_to_bad overwrites free records.
// @retail 0x16b6b0
void record_pool_adopt_records(s_record_pool *pool, long maximum_count, byte *elements)
{
	long index = 0;

	pool->is_disconnected = 0;
	pool->maximum_count = maximum_count;
	pool->data = elements;
	pool->valid = 1;
	pool->high_water_index = 0;
	pool->actual_count = 0;
	pool->free_search_start = maximum_count;
	strncpy((char *)&pool->next_salt, pool->name, sizeof(pool->next_salt));
	pool->next_salt |= k_datum_salt_high_bit;

	for (; index < pool->maximum_count; index++)
	{
		byte *datum = pool->data + pool->size * index;
		bool used = ((s_record_pool_slot *)datum)->salt != 0;

		if (TEST_FIELD_BIT(pool->initialize_to_bad) && !used)
		{
			memset(datum, k_record_pool_free_fill_byte, pool->size);
			((s_record_pool_slot *)datum)->salt = 0;
		}

		if (used)
		{
			pool->bitmap[index >> k_record_pool_word_shift] |= 1 << (index & k_record_pool_bit_mask);
		}
		else
		{
			pool->bitmap[index >> k_record_pool_word_shift] &= ~(1 << (index & k_record_pool_bit_mask));
		}

		if (used)
		{
			pool->high_water_index = index + 1;
			pool->actual_count++;
		}
		else if (index < pool->free_search_start)
		{
			pool->free_search_start = index;
		}
	}
}

// Marks a pool as valid and frees all its records.
// @retail 0x16b790
void record_pool_activate(s_record_pool *pool)
{
	pool->valid = 1;
	record_pool_release_all(pool);
}

// Frees all records at once. The salts start again from the first two letters of the pool's name with the top
// bit set.
// @retail 0x16b7a0
void record_pool_release_all(s_record_pool *pool)
{
	long index;

	pool->high_water_index = 0;
	pool->actual_count = 0;
	pool->free_search_start = 0;
	strncpy((char *)&pool->next_salt, pool->name, sizeof(pool->next_salt));
	pool->next_salt |= k_datum_salt_high_bit;

	if (TEST_FIELD_BIT(pool->initialize_to_bad))
	{
		memset(pool->data, k_record_pool_free_fill_byte, pool->size * pool->maximum_count);
	}

	for (index = 0; index < pool->maximum_count; index++)
	{
		RECORD_POOL_SLOT_AT(pool, index)->salt = 0;
	}

	memset(pool->bitmap, 0, POOL_BITMAP_BYTES(pool->maximum_count));
}

// Allocates the first free record, clears it and returns its datum index, or NONE if the pool is full.
// @retail 0x16b840
long record_pool_allocate(s_record_pool *pool)
{
	long new_datum_handle = NONE;
	long index = pool->free_search_start;
	long high_water = pool->high_water_index;
	long slot_index = NONE;

	// Reuse a hole before extending the occupied range.
	for (; index < pool->high_water_index; index++)
	{
		if (!(pool->bitmap[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask))))
		{
			slot_index = index;
			break;
		}
	}

	if (slot_index == NONE)
	{
		if (high_water < pool->maximum_count)
		{
			slot_index = high_water;
		}
	}

	if (slot_index != NONE)
	{
		byte *datum = pool->data + pool->size * slot_index;

		pool->bitmap[slot_index >> k_record_pool_word_shift] |= 1 << (slot_index & k_record_pool_bit_mask);
		pool->actual_count++;
		pool->free_search_start = slot_index + 1;
		if (pool->high_water_index <= slot_index)
		{
			pool->high_water_index = slot_index + 1;
		}

		// Keep the salt assignment here so allocation needs no call to record_pool_clear_new_record.
		memset(datum, 0, pool->size);
		((s_record_pool_slot *)datum)->salt_bits = pool->next_salt;
		pool->next_salt++;
		if (pool->next_salt == k_datum_salt_wrap)
		{
			pool->next_salt = k_datum_salt_high_bit;
		}

		new_datum_handle = (((s_record_pool_slot *)datum)->salt << k_record_pool_salt_shift) | slot_index;
	}

	return new_datum_handle;
}

// Allocates the record at the given datum index and returns that index. This consumes the pool's next
// salt even though the supplied salt replaces it. The caller must supply a nonzero salt because zero
// marks a free slot. Returns NONE if the record is in use or outside the pool.
// @retail 0x16b910
long datum_new_at_index_with_salt(s_record_pool *pool, long datum_index)
{
	long index = datum_index & k_record_pool_index_mask;
	short salt = (short)(datum_index >> k_record_pool_salt_shift);
	byte *datum;

	if (index < 0 || index >= pool->maximum_count)
	{
		return NONE;
	}

	datum = pool->data + pool->size * index;
	if (((s_record_pool_slot *)datum)->salt == 0)
	{
		pool->bitmap[index >> k_record_pool_word_shift] |= 1 << (index & k_record_pool_bit_mask);
		pool->actual_count++;
		if (index >= pool->high_water_index)
		{
			pool->high_water_index = index + 1;
		}

		record_pool_clear_new_record(pool, datum);
		((s_record_pool_slot *)datum)->salt = salt;
		return (salt << k_record_pool_salt_shift) | index;
	}

	return NONE;
}

// Allocates the slot with the given number and returns its datum index with the pool's next salt.
// Returns NONE if the slot is in use or outside the pool.
// @retail 0x16b990
long record_pool_allocate_at_index(s_record_pool *pool, long index)
{
	byte *datum;

	if (index < 0 || index >= pool->maximum_count)
	{
		return NONE;
	}

	datum = pool->data + pool->size * index;
	if (((s_record_pool_slot *)datum)->salt == 0)
	{
		pool->bitmap[index >> k_record_pool_word_shift] |= 1 << (index & k_record_pool_bit_mask);
		pool->actual_count++;
		if (index >= pool->high_water_index)
		{
			pool->high_water_index = index + 1;
		}

		record_pool_clear_new_record(pool, datum);
		return (((s_record_pool_slot *)datum)->salt << k_record_pool_salt_shift) | index;
	}

	return NONE;
}

// Clears a record and gives it the pool's next salt. The salts go from 0x8000 to 0xfffe and start again.
// @retail 0x16ba00
void record_pool_clear_new_record(s_record_pool *pool, byte *datum)
{
	memset(datum, 0, pool->size);
	((s_record_pool_slot *)datum)->salt_bits = pool->next_salt;
	pool->next_salt++;
	if (pool->next_salt == k_datum_salt_wrap)
	{
		pool->next_salt = k_datum_salt_high_bit;
	}
}

// Frees a record without checking its bounds, occupancy or salt. If it had the highest occupied index,
// high_water_index drops to one past the highest remaining record, or zero for an empty pool.
// @retail 0x16ba40
void record_pool_release(s_record_pool *pool, long datum_index)
{
	long index = datum_index & k_record_pool_index_mask;
	byte *datum = pool->data + pool->size * index;

	if (TEST_FIELD_BIT(pool->initialize_to_bad))
	{
		memset(datum, k_record_pool_free_fill_byte, pool->size);
	}

	pool->bitmap[index >> k_record_pool_word_shift] &= ~(1 << (index & k_record_pool_bit_mask));
	((s_record_pool_slot *)datum)->salt = 0;
	if (index < pool->free_search_start)
	{
		pool->free_search_start = index;
	}

	if (index + 1 == pool->high_water_index)
	{
		do
		{
			datum -= pool->size;
			pool->high_water_index--;
		}
		while (pool->high_water_index > 0 && ((s_record_pool_slot *)datum)->salt == 0);
	}

	pool->actual_count--;
}

// Gets the record of a datum index, or null if the index is -1 or the record has another salt or is free.
// @retail 0x16bae0
byte *record_pool_lookup(s_record_pool *pool, long datum_index)
{
	byte *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & k_record_pool_index_mask;

		if (index < pool->high_water_index)
		{
			byte *datum = pool->data + pool->size * index;
			short salt = ((s_record_pool_slot *)datum)->salt;

			if (salt != 0 && salt == (datum_index >> k_record_pool_salt_shift))
			{
				result = datum;
			}
		}
	}

	return result;
}

// Gets the record at an index, or null if it is free or outside the used part of the pool.
// @retail 0x16bb20
byte *datum_get_absolute(s_record_pool *pool, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < pool->high_water_index)
	{
		byte *datum = pool->data + pool->size * index;

		if (((s_record_pool_slot *)datum)->salt != 0)
		{
			result = datum;
		}
	}

	return result;
}

// Makes a datum index from the slot number and its current salt, even when the slot is free.
// @retail 0x16bb50
long index_to_datum_index(s_record_pool *pool, long index)
{
	long result = NONE;

	if (index != NONE)
	{
		result = (RECORD_POOL_SLOT_AT(pool, index)->salt << k_record_pool_salt_shift) | index;
	}

	return result;
}

// Moves an iterator to the next record in use and returns it, or null after the last one.
// @retail 0x16bb70
byte *record_pool_iterator_step(s_record_pool_iterator *iterator)
{
	s_record_pool *pool = iterator->data;
	long index = record_pool_get_next_used_index(pool, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = pool->data + pool->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_record_pool_slot *)result)->salt << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = pool->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}

	return result;
}

// Returns the datum index of the next record in use after the given one, or the first one for -1. Returns -1
// after the last one.
// @retail 0x16bbc0
long record_pool_next_used(s_record_pool *pool, long datum_index)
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
		start = (datum_index & k_record_pool_index_mask) + 1;
	}

	index = record_pool_get_next_used_index(pool, start);
	result = NONE;
	if (index != NONE)
	{
		result = (RECORD_POOL_SLOT_AT(pool, index)->salt << k_record_pool_salt_shift) | index;
	}

	return result;
}

// Returns the first index in use at or after the given one, or -1.
// @retail 0x16bc00
long record_pool_get_next_used_index(s_record_pool *pool, long index)
{
	long result = NONE;

	if (index >= 0)
	{
		for (; index < pool->high_water_index; index++)
		{
			if (pool->bitmap[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
			{
				result = index;
				break;
			}
		}
	}

	return result;
}
