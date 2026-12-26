/* Collision queries write unrecognized commands to the first standard physics stream and flush it immediately. */

#ifndef HAVOK_OUTPUT_STREAMS_H
#define HAVOK_OUTPUT_STREAMS_H

#include "havok_text_stream.h"

/* Tree queries get the first standard stream through slot_1. The error handler uses the second. */
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *first_stream() { return 0; }
};

struct c_havok_flushable_stream;

/* The query asks the text stream to flush its destination. */
struct c_havok_text_stream_flush_view
{
	char unknown0[0x8];
	c_havok_flushable_stream *stream;

	/* The buffered writer supplies no return value. Callers ignore the result. */
	long havok_text_stream_flush_target();
};

extern c_havok_output_stream_source *g_havok_output_streams;

#endif
