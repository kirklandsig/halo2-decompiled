/* The loading screen tracks the current copy from disc to the map cache. */

#ifndef MAP_TRANSFER_STATUS_H
#define MAP_TRANSFER_STATUS_H

#include "base_definitions.h"

/* A queued or active copy counts as pending. The optional fraction runs from 0 to 1 and uses byte counts
   only while the data is copied. Cleanup reports 1 even after a failed or cancelled copy. */
bool __fastcall cache_copy_is_pending(real *progress);

/* Returns 1 for a cached map, the copy fraction for the current map and 0 for all others, including
   a map waiting in the queue. */
real __fastcall cache_copy_progress_for_map(char const *map_name);

#endif
