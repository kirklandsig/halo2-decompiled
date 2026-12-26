/* Copies a map from disc to a cache file on the hard disk. */

#ifndef CACHE_COPY_STATE_MACHINE_H
#define CACHE_COPY_STATE_MACHINE_H

/* Call when g_cache_copy_globals.done is true. Advances one step and returns true even when idle
   or waiting for a slot or buffer. A failed step records a failure, starts cleanup and returns false.
   Cleanup requests another attempt if the map is still below the failure limit. */
bool __fastcall cache_copy_advance(void);

#endif
