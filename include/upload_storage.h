/* The upload of a game's results to a server: the buffer with the packed results and how far the attempts
   are. The functions are in online_storage.cpp and online_result_upload.cpp. */

#ifndef UPLOAD_STORAGE_H
#define UPLOAD_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_upload_storage
{
    dword buffer;           /* the address of the buffer, 0 for none */
    long capacity;          /* the size of the buffer, in bytes */
    long bytes_written;
    byte upload_pending;    /* set while a result waits to be uploaded */
    byte unknown_d[0x3];
    long attempt_count;     /* the failed upload attempts; picks the server to try */
    dword expires;          /* the tick count, in milliseconds, at which the attempts end */
};

extern s_upload_storage g_upload_storage;
typedef char assert_upload_offset_0[(offsetof(s_upload_storage, buffer) == 0x0) ? 1 : -1];
typedef char assert_upload_offset_4[(offsetof(s_upload_storage, capacity) == 0x4) ? 1 : -1];
typedef char assert_upload_offset_8[(offsetof(s_upload_storage, bytes_written) == 0x8) ? 1 : -1];
typedef char assert_upload_offset_c[(offsetof(s_upload_storage, upload_pending) == 0xc) ? 1 : -1];
typedef char assert_upload_offset_10[(offsetof(s_upload_storage, attempt_count) == 0x10) ? 1 : -1];
typedef char assert_upload_offset_14[(offsetof(s_upload_storage, expires) == 0x14) ? 1 : -1];

typedef char assert_upload_size[(sizeof(s_upload_storage) == 0x18) ? 1 : -1];

#endif
