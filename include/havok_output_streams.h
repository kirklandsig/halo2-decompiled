/* Collision queries write unrecognized commands to the first standard physics stream and flush it immediately. */

#ifndef HAVOK_OUTPUT_STREAMS_H
#define HAVOK_OUTPUT_STREAMS_H

#include "havok_text_stream.h"

/* View of the standard streams used by tree queries. The error handler uses a separate second stream. */
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *slot_1() { return 0; }
};

/* The query asks the text stream to flush its destination. */
struct c_havok_text_stream_flush_view
{
	/* The buffered writer supplies no return value. Callers ignore the result. */
	long havok_text_stream_flush_target();
};

extern c_havok_output_stream_source *g_havok_output_streams;

#endif
