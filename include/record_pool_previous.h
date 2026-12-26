/* Walking backwards through the occupied slots of a record pool. */

#ifndef RECORD_POOL_PREVIOUS_H
#define RECORD_POOL_PREVIOUS_H

struct s_record_pool;

/* Searches backward for an occupied slot and returns its datum index, or NONE if none is found.
   Pass NONE to start at the last occupied slot. Otherwise only the slot number is used, and the search
   starts one slot below it. If that first slot is below zero or at or above high_water_index, which is
   one past the last occupied slot, the function returns NONE without searching.
   A scan through an empty slot zero reads one more salt before the array and still returns NONE. */
long __fastcall record_pool_previous_used(s_record_pool *pool, long datum_index);

#endif
