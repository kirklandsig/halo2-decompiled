/* Tells whether the game is copying a map from disc to the map cache on the hard disk, and how far the copy has
   come. The loading screen shows the fraction. */

#ifndef MAP_TRANSFER_STATUS_H
#define MAP_TRANSFER_STATUS_H

#include "base_definitions.h"

/* Returns true if a map copy is queued or active. If progress is supplied, writes a fraction from 0 to 1.
   Only the data copy uses byte counts. Cleanup reports 1 even after a failed or canceled copy. */
bool __fastcall cache_copy_is_pending(real *progress);

/* Returns 1 for a cached map, the fraction copied for the map being copied and 0 for all others,
   including a map waiting in the queue. */
real __fastcall cache_copy_progress_for_map(char const *map_name);

#endif
