/* Requests to copy maps from the disc to the cache files on the hard disk: which file a map name stands
   for, whether it is in the cache, being copied or waiting, and how often its copy has failed. */

#ifndef CACHE_COPY_REQUESTS_H
#define CACHE_COPY_REQUESTS_H

/* Returns the slot of the cache file that holds a map, or NONE. */
long __fastcall cache_file_find(char const *map_name);

/* Clears the count of failed copies of a map, once it has been copied. */
void __fastcall cache_copy_forget(char const *map_name);

/* Counts a failed copy of a map. A map without a record takes a free one, or the one that was used longest
   ago. The result of the last call is not used, as in the original. */
void __stdcall cache_copy_record_failure(char const *map_name);

/* Tells whether the copy of a map has failed so often that it is not tried again. */
bool __fastcall cache_copy_has_failed(char const *map_name);

/* Gives the copy buffer back to the texture cache. */
void __fastcall cache_copy_buffer_release(void);

/* Makes the copy buffer the given size in bytes, with memory from the texture cache. Leaves no buffer when
   no memory is free. */
void __fastcall cache_copy_buffer_resize(long size);

/* Returns the priority of the copy in progress if it is of this map, or else NONE. */
long __fastcall cache_copy_current_priority(char const *map_name);

/* Returns the priority of the waiting copy if it is of this map, or else NONE. */
long __fastcall cache_copy_queued_priority(char const *map_name);

/* Returns the priority of the copy of a map, in progress or waiting, or NONE. */
long __fastcall cache_copy_priority(char const *map_name);

/* Where a map is, for the copy from disc. */
enum e_map_location
{
	_map_location_none = 0,                /* only on the disc */
	_map_location_queued,                  /* waits to be copied */
	_map_location_copying,
	_map_location_cached,                  /* on the hard disk */
	_map_location_failed                   /* the copy failed k_maximum_map_copy_failures times */
};

enum { k_maximum_map_copy_failures = 3 };

/* Returns an e_map_location. A cached map takes precedence over the failure count, then the active and the queued
   request are checked. */
long __fastcall map_location_get(char const *map_name);

/* Tells whether two map names stand for the same file. */
bool __fastcall map_names_equal(char const *map_name, char const *other_map_name);

/* Accepts cached maps and updates the priority of existing requests. */
bool __fastcall map_copy_request(char const *map_name, long priority);

#endif
