/* Walking backwards through the occupied slots of a record pool. */

#ifndef RECORD_POOL_PREVIOUS_H
#define RECORD_POOL_PREVIOUS_H

struct s_record_pool;

/* Returns the preceding occupied slot's datum index, or NONE if there is no earlier record.
   Pass NONE to start at the last occupied slot. Otherwise only the slot number is used.
   Starting at slot zero returns NONE immediately. A scan through an empty slot zero reads
   one more salt before the array and still returns NONE. */
long __fastcall record_pool_previous_used(s_record_pool *pool, long datum_index);

#endif
