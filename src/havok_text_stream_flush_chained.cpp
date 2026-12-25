// @flags /O2 /GL-
// This flush operation returns the text stream so the caller can continue writing to it.

#include "havok_text_stream_flush_chained.h"

class c_havok_flushed_stream
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void flush() = 0;
};

struct c_havok_flushed_text_stream
{
	void *vtable;
	long field_4;
	c_havok_flushed_stream *stream;
};

// @retail 0x2d9070
c_havok_flushed_text_stream *__cdecl havok_text_stream_flush_and_return(c_havok_flushed_text_stream *writer)
{
	writer->stream->flush();
	return writer;
}
