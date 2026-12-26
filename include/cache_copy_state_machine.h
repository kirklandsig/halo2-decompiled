/* Copies a map from disc to a cache file on the hard disk. */

#ifndef CACHE_COPY_STATE_MACHINE_H
#define CACHE_COPY_STATE_MACHINE_H

/* Advances the copy one step and returns true if the step detects no failure, even when idle
   or waiting for a slot or buffer. Call only when g_cache_copy_globals.done is true.
   A failed step records a failure, starts cleanup and returns false. After a failure, cleanup
   requests another attempt if the map is still below the failure limit. */
bool __fastcall cache_copy_advance(void);

#endif
