#ifndef HAVOK_OUTPUT_STREAMS_H
#define HAVOK_OUTPUT_STREAMS_H

#include "havok_text_stream.h"

// The second slot supplies the stream for reporting and flushing command errors.
class c_havok_output_stream_source
{
public:
	virtual void slot_0() {}
	virtual c_havok_text_stream *slot_1() { return 0; }
};

struct c_havok_text_stream_flush_view
{
	long havok_text_stream_flush_target();
};

extern c_havok_output_stream_source *g_havok_output_streams;

#endif
