/* Collision queries write unrecognized commands to the first standard physics stream and flush it immediately. */

#ifndef HAVOK_OUTPUT_STREAMS_H
#define HAVOK_OUTPUT_STREAMS_H

#include "havok_text_stream.h"

/* The owner of the standard text streams, c_havok_standard_streams, as the tree queries see it.
   They call first_stream. The error handler uses the second stream. */
class c_havok_output_stream_source
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual c_havok_text_stream *first_stream() { return 0; }
};

struct c_havok_flushable_stream;

/* The query asks the text stream to flush its destination. */
struct c_havok_text_stream_flush_view
{
	char unknown0[0x8];
	c_havok_flushable_stream *stream;

	/* Asks the stream's destination to flush pending output.
	   The buffered writer supplies no return value, so callers ignore the result. */
	long havok_text_stream_flush_target();
};

extern c_havok_output_stream_source *g_havok_output_streams;

#endif
