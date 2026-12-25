/* Copies a map from disc to a cache file on the hard disk. */

#ifndef CACHE_COPY_STATE_MACHINE_H
#define CACHE_COPY_STATE_MACHINE_H

/* Returns false on failure, records it against the map and jumps to cleanup at step 17. */
bool __fastcall cache_copy_advance(void);

#endif
