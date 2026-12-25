/* online_storage.cpp keeps the packed game results here while it tries the upload servers.
   online_result_upload.cpp counts failures and decides when to give up. */

#ifndef UPLOAD_STORAGE_H
#define UPLOAD_STORAGE_H

#include "layout_checks.h"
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
CHECK_OFFSET(s_upload_storage, buffer, 0x0);
CHECK_OFFSET(s_upload_storage, capacity, 0x4);
CHECK_OFFSET(s_upload_storage, bytes_written, 0x8);
CHECK_OFFSET(s_upload_storage, upload_pending, 0xc);
CHECK_OFFSET(s_upload_storage, attempt_count, 0x10);
CHECK_OFFSET(s_upload_storage, expires, 0x14);

CHECK_SIZE(s_upload_storage, 0x18);

#endif
