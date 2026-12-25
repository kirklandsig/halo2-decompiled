/* The uploader reads a multipart HTTP request in chunks. */

#ifndef HTTP_UPLOAD_READ_H
#define HTTP_UPLOAD_READ_H

#include "base_definitions.h"

struct s_http_upload;

/* The path must be nonempty and the source must be memory (kind 1) or a file (kind 2). Reading from
   position zero rebuilds the headers, including on a retry. */
bool __fastcall http_upload_read_next(s_http_upload *upload, byte *buffer, long maximum, long *written);

#endif
