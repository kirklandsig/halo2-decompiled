/* Handles map copy requests, compares map paths and manages the copy buffer borrowed from the texture cache.
   The map cache tracks the active copy, one waiting request and failures for each map path. */

#ifndef CACHE_COPY_REQUESTS_H
#define CACHE_COPY_REQUESTS_H

/* Where the loader can find a map. */
enum e_map_location
{
	_map_location_none = 0,                /* neither cached nor requested, below the failure limit */
	_map_location_queued,                  /* waits to be copied */
	_map_location_copying,
	_map_location_cached,                  /* on the hard disk */
	_map_location_failed                   /* the copy failed k_maximum_map_copy_failures times */
};

enum { k_maximum_map_copy_failures = 3 };

/* Returns the slot of the cache file that holds a map, or NONE. */
long __fastcall cache_file_find(char const *map_name);

/* Clears the count of failed copies of a map, once it has been copied. */
void __fastcall cache_copy_forget(char const *map_name);

/* Counts a failed copy of a map. Uses a free record or replaces the one with the oldest failure.
   The game repeats the lookup at the end and discards its result. */
void __stdcall cache_copy_record_failure(char const *map_name);

/* True while the map has a record of at least k_maximum_map_copy_failures failed copies. */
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

/* Returns an e_map_location. A cached map takes precedence over the failure count, then the active and the queued
   request are checked. */
long __fastcall map_location_get(char const *map_name);

/* Returns true if both names give the same lowercase path after truncation to 255 characters.
   Only a literal t:\ or w:\ prefix keeps the folders. Other names use the last backslash-separated
   component under the disc's maps folder. After any leading dots, the first dot ends the name.
   The game adds .map before truncating the path. */
bool __fastcall map_names_equal(char const *map_name, char const *other_map_name);

/* Requests a map copy at the given e_map_copy_priority. Returns true for a cached map or an accepted request.
   An existing request gets the new priority. A new request replaces the waiting request unless the waiting
   priority is higher. Rejects maps that reach the failure limit.
   A waiting copy of equal or higher priority stops the active copy if it has not reached cleanup,
   even when this request is refused. */
bool __fastcall map_copy_request(char const *map_name, long priority);

#endif
