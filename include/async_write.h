/* The queued file write without options, as the cache, font and game state writers use it. */

#ifndef ASYNC_WRITE_H
#define ASYNC_WRITE_H

#include "async.h"

// Queues a write to a position in a file, without a flush afterwards (async_write_queue_task).
inline long async_write_queue_task_no_flush(s_file_handle file, void const *buffer, dword size, dword offset, long category, long priority, dword *bytes_written, bool volatile *done)
{
	return async_write_queue_task(file, buffer, size, offset, s_file_write_flags(0), category, priority, bytes_written, done);
}

#endif
