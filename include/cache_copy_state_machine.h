/* Copies a map from disc to a cache file on the hard disk. */

#ifndef CACHE_COPY_STATE_MACHINE_H
#define CACHE_COPY_STATE_MACHINE_H

/* Advances one step after any queued operation finishes. Waiting for a slot or buffer still returns true.
   A failed step records a failure, starts cleanup and returns false. Cleanup can request another attempt. */
bool __fastcall cache_copy_advance(void);

#endif
