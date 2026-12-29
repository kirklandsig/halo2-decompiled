/* Use new_pool when the game allocates records and pool_of when the test supplies them.
   The allocated block ends at an inaccessible page to catch writes past its end. */

#include "../../../include/base/data_array.h"
#include "../network_limits/limits.h"

/* Makes an empty, active pool with one bit per slot in its occupancy bitmap. */
static s_record_pool *new_pool(char const *name, long count, long size)
{
	long const bitmap_words = (count + k_record_pool_bit_mask) >> k_record_pool_word_shift;
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(
		sizeof(s_record_pool) + count * size + bitmap_words * sizeof(dword));
	record_pool_initialize_in_place(pool, name, count, size, 0, NULL);
	record_pool_activate(pool);
	return pool;
}

/* Supplies just the pool header for functions that index the records directly. */
static s_record_pool *pool_of(void *records)
{
	s_record_pool *pool = (s_record_pool *)memory_before_a_wall(sizeof(s_record_pool));
	pool->data = (byte *)records;
	return pool;
}
