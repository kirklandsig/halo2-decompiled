/* Reclaims swarms when the game runs critically short of object memory or headers. */

#ifndef SWARM_GARBAGE_COLLECTION_H
#define SWARM_GARBAGE_COLLECTION_H

/* Deletes leaderless swarms. For sleeping leaders with a deactivation time, removes the actor
   and its unit or swarm. Returns the selected swarms' total creature count, zero while AI is inactive.
   Always clears *again so the collector advances to the next step. The other arguments are unused. */
long __stdcall garbage_delete_swarms(
	long level, void *buffer, long size, bool *again, void *unused, long unused_size);

#endif
