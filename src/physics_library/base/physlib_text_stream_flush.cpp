// @flags /O2 /GL-
// A text stream asks its destination to flush pending output. The buffered writer's flush_stream
// returns void, so callers cannot rely on the value returned here.

#include "physlib_output_streams.h"

// Buffered and debug writers use the same slot for flushing.
struct c_physlib_flushable_stream
{
    virtual void destructor_slot() = 0;
    virtual void status_slot() = 0;
    virtual void write_slot() = 0;
    virtual long flush_stream() = 0;
};

// @retail 0x2d9060
long c_physlib_text_stream_flush_view::physlib_text_stream_flush_target()
{
    return destination->flush_stream();
}
