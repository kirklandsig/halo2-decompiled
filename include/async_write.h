/* ASYNC_WRITE.H: the positioned write with no options, as the cache file and font writers expand it */

#ifndef ASYNC_WRITE_H
#define ASYNC_WRITE_H

#include "async.h"

/* a positioned write with no options (nothing is flushed afterwards). The handle goes by value and
   the empty options are built inside, so an expanded call loads the handle ahead of the write's other
   arguments and builds the options zero after them (cache_files_open_slots, cache_copy_advance,
   player_configuration_cache_save, fonts_copy_to_utility_drive, 0x2151f0) */
inline long function_1a1050_no_flush(s_file_handle file, void const *buffer, dword size, dword offset, long category, long priority, dword *bytes_written, bool volatile *done)
{
	return async_write_queue_task(file, buffer, size, offset, s_file_write_flags(0), category, priority, bytes_written, done);
}

#endif
