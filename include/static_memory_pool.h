/* The game reserves pools of fixed-size records, mainly for sound, in the static memory pool. */

#ifndef STATIC_MEMORY_POOL_H
#define STATIC_MEMORY_POOL_H

struct s_record_pool;

/* Sets the flag that says the static memory pool is initialized, when a new map begins. */
void static_memory_pool_mark_initialized(void);

/* Return a four-byte aligned pool for maximum_count records of record_size bytes each. The caller must
   ensure that the static memory has room, and set valid in the pool before using it.
   Add the allocation size to the checksum, including alignment padding, header, records and
   in-use bitmap. */
s_record_pool *__fastcall record_pool_new_in_static_memory(long maximum_count, const char *name, long record_size);

#endif
