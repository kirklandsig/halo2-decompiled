/* Reclaims swarms when the game runs critically short of object memory. */

#ifndef SWARM_GARBAGE_COLLECTION_H
#define SWARM_GARBAGE_COLLECTION_H

/* Removes leaderless swarms and those with sleeping leaders that have a recorded deactivation time.
   Removes those leaders too. Returns the number of creatures selected, zero while AI is inactive.
   Always clears *again after one pass. The other collection arguments are unused. */
long __stdcall garbage_delete_swarms(
	long level, void *buffer, long size, bool *again, void *unused, long unused_size);

#endif
