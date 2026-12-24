// @flags /O2 /GL-
// Havok (third-party physics library): forwards to a virtual method of
// the object held at offset 0x8.

struct c_havok_flushable_stream
{
    virtual void v0() = 0;
    virtual void v1() = 0;
    virtual void v2() = 0;
    virtual long forwarded() = 0;
};

struct c_havok_text_stream_flush_view
{
    char unknown0[0x8];
    c_havok_flushable_stream *field_8;

    long havok_text_stream_flush_target();
};

// Flushes the stream beneath a text stream.
// @retail 0x2d9060
long c_havok_text_stream_flush_view::havok_text_stream_flush_target()
{
    return field_8->forwarded();
}
