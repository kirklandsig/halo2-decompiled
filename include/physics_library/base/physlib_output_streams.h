/* The standard text streams of the physics library, as the tree queries use them.
   A tree query runs the commands stored in a search tree. If it does not know a command, it reports the
   number of the command to the first stream. It flushes the stream immediately because it then stops the
   game with a null write. */

#ifndef PHYSLIB_OUTPUT_STREAMS_H
#define PHYSLIB_OUTPUT_STREAMS_H

#include "physlib_text_stream.h"

/* The owner of the standard text streams, c_physlib_standard_streams, as the tree queries see it.
   They call first_stream. The error handler uses the second stream. */
class c_physlib_output_stream_source
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual c_physlib_text_stream *first_stream() { return 0; }
};

/* The destination of a text stream, defined in physlib_text_stream_flush.cpp. */
struct c_physlib_flushable_stream;

/* This view of c_physlib_text_stream has its destination as a stream that a query can flush. */
struct c_physlib_text_stream_flush_view
{
	char reference_header[sizeof(c_sized_reference_base)]; /* Virtual table, block size and reference count. */
	c_physlib_flushable_stream *destination;

	/* Asks the stream's destination to flush pending output.
	   The buffered writer supplies no return value, so callers ignore the result. */
	long physlib_text_stream_flush_target();
};

/* The program's one owner of the standard text streams. */
extern c_physlib_output_stream_source *g_physlib_output_streams;

#endif
