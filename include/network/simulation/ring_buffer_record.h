/* A simulation view, the record for one remote machine, queues game state and subsequent updates
   for a joining machine. The queue wraps from the end of its storage back to the beginning. */

#ifndef RING_BUFFER_RECORD_H
#define RING_BUFFER_RECORD_H

#include "base_definitions.h"

/* The view supplies the storage. As it removes bytes, it advances start modulo size and decreases used. */
struct s_ring_buffer
{
	long size;   /* capacity in bytes */
	byte *data;
	long start;  /* byte offset of the first unread byte */
	long used;   /* unread bytes, from zero to size */

	/* Copies count bytes into or out of the buffer at byte offset from data, wrapping once if needed.
	   Neither copy checks the space available or changes start or used. */
	void write_wrapped(long count, long offset, const void *source);
	void read_wrapped(long offset, long count, void *destination);

	/* Appends count bytes and returns their starting offset. If they do not fit, leaves the queue
	   unchanged and returns NONE. A zero count gives the next write offset. */
	long write(long count, const void *source);
};

#endif
