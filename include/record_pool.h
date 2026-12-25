/* The record pool: a fixed number of records of one size, which are allocated and freed one at a time. */

#ifndef RECORD_POOL_H
#define RECORD_POOL_H

#include "base_definitions.h"

struct s_record_pool;
class c_data_allocator;

/* Allocates a pool with its records and used bits in one block. The records start at a multiple of 1 <<
   alignment_bits. The pool is not valid until record_pool_activate is called. */
s_record_pool *__fastcall data_new(
	const char *name, long maximum_count, long size, long alignment_bits, c_data_allocator *allocator);

/* Frees all records at once. The salts start again from the first two letters of the pool's name with the
   top bit set. */
void __fastcall record_pool_release_all(s_record_pool *data);

/* Allocates the first free record, clears it and returns its datum index, or -1 if the pool is full. */
long __fastcall record_pool_allocate(s_record_pool *data);

/* Allocates the record at a given index and returns its datum index, or -1 if it is in use or outside the
   pool. */
long __fastcall record_pool_allocate_at_index(s_record_pool *data, long index);

/* Frees a record without checking its salt. If it had the highest occupied index, high_water_index drops
   to one past the highest remaining record, or zero for an empty pool. */
void __fastcall record_pool_release(s_record_pool *data, long datum_index);

/* Gets the record of a datum index, or null if the index is -1 or the record has another salt or is free. */
byte *__fastcall record_pool_lookup(s_record_pool *data, long datum_index);

/* Returns the first index in use at or after the given one, or -1. */
long __fastcall record_pool_get_next_used_index(s_record_pool *data, long index);

#endif
