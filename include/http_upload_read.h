/* Assembles the outgoing multipart HTTP request in chunks for s_http_connection::send. */

#ifndef HTTP_UPLOAD_READ_H
#define HTTP_UPLOAD_READ_H

#include "base_definitions.h"

struct s_http_upload;

/* Copy up to maximum bytes and return true if the caller can use the buffer.
   Advance the request position by the count reported in written.
   Position zero rebuilds the headers. At the end of the request return true with zero bytes written.
   An empty path or a source other than memory or file returns false without setting written.
   A file error also returns false but counts the requested bytes. Discard the buffer on failure. */
bool __fastcall http_upload_read_next(s_http_upload *upload, byte *buffer, long maximum, long *written);

#endif
