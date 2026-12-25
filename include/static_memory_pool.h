/* The static memory pool: one block of memory from which mainly the sound code cuts its record pools. */

#ifndef STATIC_MEMORY_POOL_H
#define STATIC_MEMORY_POOL_H

struct s_record_pool;

/* Sets the flag that says the static memory pool is initialized, when a new map begins. */
void static_memory_pool_mark_initialized(void);

/* Cuts a named pool of records from the static memory, on a 4-byte boundary, and adds its size to the
   checksum. It does not check that the block has room. */
s_record_pool *__fastcall record_pool_new_in_static_memory(long maximum_count, const char *name, long size);

#endif
