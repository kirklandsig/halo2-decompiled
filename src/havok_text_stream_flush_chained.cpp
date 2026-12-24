// @flags /O2 /GL-
// Havok (third-party physics library): flushing a stream.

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

// Flushes a text stream and returns it.
// @retail 0x2d9070
c_havok_flushed_text_stream *__cdecl havok_text_stream_flush_and_return(c_havok_flushed_text_stream *writer)
{
	writer->stream->flush();
	return writer;
}
