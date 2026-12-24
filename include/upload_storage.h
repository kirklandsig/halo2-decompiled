/* online_storage.cpp keeps the packed game results here while it tries the upload servers.
   online_result_upload.cpp counts failures and decides when to give up. */

#ifndef UPLOAD_STORAGE_H
#define UPLOAD_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_upload_storage
{
    dword buffer;           /* Zero means no buffer is allocated. */
    long capacity;          /* Capacity is measured in bytes. */
    long bytes_written;     /* The upload includes an eight-byte header. */
    byte upload_pending;    /* This stays set during the upload and retries. */
    byte unknown_d[0x3];
    long attempt_count;     /* The failure count selects the next server in rotation. */
    dword expires;          /* The tick count in milliseconds marks a two-minute deadline. */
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
