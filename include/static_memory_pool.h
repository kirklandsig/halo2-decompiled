/* The game reserves pools of fixed-size records, mainly for sound, in the static memory pool. */

#ifndef STATIC_MEMORY_POOL_H
#define STATIC_MEMORY_POOL_H

struct s_record_pool;

/* Sets the flag that says the static memory pool is initialized, when a new map begins. */
void static_memory_pool_mark_initialized(void);

/* Cuts a four-byte aligned pool for maximum_count records of record_size bytes each from the static
   memory, adds its allocation size to the checksum and returns it. The size includes alignment padding,
   the header, the records and the in-use bitmap. The caller must ensure that the static memory has room
   and activate the pool (set valid and clear its records with record_pool_release_all) before using it. */
s_record_pool *__fastcall record_pool_new_in_static_memory(long maximum_count, const char *name, long record_size);

#endif
