/* The loading screen tracks the current copy from disc to the map cache. */

#ifndef MAP_TRANSFER_STATUS_H
#define MAP_TRANSFER_STATUS_H

#include "base_definitions.h"

/* A queued or active copy counts as pending. The optional fraction runs from 0 to 1 and uses byte counts
   only while the data is copied. Cleanup reports 1 even after a failed or cancelled copy. */
bool __fastcall cache_copy_is_pending(real *progress);

/* A cached map counts as complete. Only the map being copied can report partial progress. */
real __fastcall cache_copy_progress_for_map(char const *map_name);

#endif
