/* The physics library's error handler flushes the destination after each message. This helper
   returns the same text stream so the caller can continue writing. */

#ifndef PHYSLIB_TEXT_STREAM_FLUSH_CHAINED_H
#define PHYSLIB_TEXT_STREAM_FLUSH_CHAINED_H

class c_physlib_text_stream;

c_physlib_text_stream *__cdecl physlib_text_stream_flush_and_return(c_physlib_text_stream *writer);

#endif
