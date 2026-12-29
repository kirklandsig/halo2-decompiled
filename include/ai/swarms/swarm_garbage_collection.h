/* Reclaims swarms when the game runs critically short of object memory. */

#ifndef SWARM_GARBAGE_COLLECTION_H
#define SWARM_GARBAGE_COLLECTION_H

/* Removes swarms without an actor and those whose actor is asleep with a recorded deactivation time.
   Removes those actors too. Returns the total creature count of the selected swarms, zero while AI is inactive.
   Always clears *again so the collector advances to the next step. The other arguments are unused. */
long __stdcall garbage_delete_swarms(
	long level, void *buffer, long size, bool *again, void *unused, long unused_size);

#endif
