/* The step of the garbage collection that deletes swarms. g_object_garbage_collection_table has it among
   the steps for a critical shortage of object memory. */

#ifndef SWARM_GARBAGE_COLLECTION_H
#define SWARM_GARBAGE_COLLECTION_H

/* In one pass, removes swarms without actors and those whose actors no longer receive updates and have a
   recorded deactivation time (offset 0x10, initially NONE). */
long __stdcall garbage_delete_swarms(
	long level, void *buffer, long size, bool *again, void *unused, long maximum);

#endif
