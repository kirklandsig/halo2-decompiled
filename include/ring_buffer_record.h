/* A ring buffer: used bytes from start on, which go on at the beginning of data when they reach its end. */

#ifndef RING_BUFFER_RECORD_H
#define RING_BUFFER_RECORD_H

#include "base_definitions.h"

struct s_ring_buffer
{
	/* These two copy bytes at an offset, in two parts where they wrap. They leave start and used alone. */
	void write_wrapped(long count, long offset, const void *source);
	void read_wrapped(long offset, long count, void *destination);
	/* Returns the offset of the appended block, or NONE if it does not fit. */
	long write(long count, const void *source);

	long size;
	byte *data;
	long start;
	long used;
};

#endif
