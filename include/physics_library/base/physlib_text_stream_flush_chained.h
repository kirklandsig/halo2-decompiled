/* The error handler flushes the second stream after writing text directly to it.
   This helper returns the same text stream for further writes. */

#ifndef PHYSLIB_TEXT_STREAM_FLUSH_CHAINED_H
#define PHYSLIB_TEXT_STREAM_FLUSH_CHAINED_H

class c_physlib_text_stream;

c_physlib_text_stream *__cdecl physlib_text_stream_flush_and_return(c_physlib_text_stream *writer);

#endif
