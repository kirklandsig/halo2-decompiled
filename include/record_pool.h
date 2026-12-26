/* A pool holds a fixed number of equal-sized records. A datum index combines the slot number
   in the low 16 bits with a salt in the high 16 so lookup can detect a reused slot. */

#ifndef RECORD_POOL_H
#define RECORD_POOL_H

#include "base_definitions.h"

struct s_record_pool;
class c_data_allocator;

/* Returns a new pool or null if allocation fails. Each record takes size bytes including its salt.
   The first starts on a boundary of 1 << alignment_bits bytes. Call record_pool_activate before
   allocating records. Both that function and the pool layout are in data_array.h. */
s_record_pool *__fastcall data_new(
	const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator);

/* Frees all records at once. The salts start again from the first two letters of the pool's name with the
   top bit set. */
void __fastcall record_pool_release_all(s_record_pool *pool);

/* Allocates the first free record, clears it and returns its datum index, or NONE if the pool is full. */
long __fastcall record_pool_allocate(s_record_pool *pool);

/* Takes a slot number without a salt. Clears the slot, assigns the pool's next salt and returns
   the datum index, or NONE if the slot is occupied or outside the pool. */
long __fastcall record_pool_allocate_at_index(s_record_pool *pool, long index);

/* The caller must supply an occupied slot. Uses only the low 16 bits of datum_index and checks
   neither the bounds nor the salt. Freeing the highest occupied slot drops high_water_index
   to one past the highest remaining record, or zero for an empty pool. */
void __fastcall record_pool_release(s_record_pool *pool, long datum_index);

/* Returns the record or null for NONE, a slot outside the occupied range, a free slot or a stale salt. */
byte *__fastcall record_pool_lookup(s_record_pool *pool, long datum_index);

/* Returns the first occupied slot number at or after index, or NONE for a negative index or no match. */
long __fastcall record_pool_get_next_used_index(s_record_pool *pool, long index);

#endif
