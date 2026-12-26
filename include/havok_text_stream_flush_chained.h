/* Havok's error handler flushes the destination after each message. This helper returns the same
   text stream so the caller can continue writing. */

#ifndef HAVOK_TEXT_STREAM_FLUSH_CHAINED_H
#define HAVOK_TEXT_STREAM_FLUSH_CHAINED_H

struct c_havok_flushed_text_stream;

c_havok_flushed_text_stream *__cdecl havok_text_stream_flush_and_return(c_havok_flushed_text_stream *writer);

#endif
