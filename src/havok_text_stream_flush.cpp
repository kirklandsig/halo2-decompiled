// @flags /O2 /GL-
// A text stream asks its destination to flush pending output. The buffered writer's flush_stream
// returns void, so callers cannot rely on the value returned here.

struct c_havok_flushable_stream
{
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void v2() = 0;
    virtual long flush_stream() = 0;
};

struct c_havok_text_stream_flush_view
{
    char unknown0[0x8];
    c_havok_flushable_stream *stream;

    long havok_text_stream_flush_target();
};

// @retail 0x2d9060
long c_havok_text_stream_flush_view::havok_text_stream_flush_target()
{
    return stream->flush_stream();
}
