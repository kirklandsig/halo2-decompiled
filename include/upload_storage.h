/* The game keeps one compressed results file in memory while it tries each upload server. */

#ifndef UPLOAD_STORAGE_H
#define UPLOAD_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"

/* Online storage fills the buffer and keeps the same deadline across retries. */
struct s_upload_storage
{
	dword buffer;          /* Address of the allocation, zero if absent. */
	long capacity;         /* Bytes requested, even if allocation fails. */
	long bytes_written;    /* Includes the eight-byte header once the file is ready. */
	byte upload_pending;   /* Stays set during retries. */
	byte unknown_d[0x3];
	long attempt_count;    /* Failures since packing or the last change in service connectivity.
	                          Selects the next server in rotation. */
	dword expires;         /* GetTickCount deadline in milliseconds, two minutes after packing. */
};
CHECK_OFFSET(s_upload_storage, buffer, 0x0);
CHECK_OFFSET(s_upload_storage, capacity, 0x4);
CHECK_OFFSET(s_upload_storage, bytes_written, 0x8);
CHECK_OFFSET(s_upload_storage, upload_pending, 0xc);
CHECK_OFFSET(s_upload_storage, attempt_count, 0x10);
CHECK_OFFSET(s_upload_storage, expires, 0x14);
CHECK_SIZE(s_upload_storage, 0x18);

extern s_upload_storage g_upload_storage;

#endif
