// @flags /O2 /Gr
/* Copies a map from disc to a cache file on the hard disk. Start at cache_copy_advance.
   It checks the source map, clears the destination header and copies the data in pieces.
   It writes the new header only after the checksum matches and the data has been flushed.
   When a step queues a file operation, the caller waits for it to finish before advancing the copy. */

#include "base_definitions.h"
#include "async.h"
#include "async_write.h"
#include "async_file_tasks.h"
#include "map_tags_and_load_progress.h"
#include <string.h>
#include "map_file_path.h"
#include "cache_copy_globals.h"
#include "cache_copy_state_machine.h"
#include "files.h"
#include "checksum_mmx.h"
#include "cache_copy_requests.h"
#include "cache_file_slots.h"

// This view of s_cache_file in cache_file_record.h has the handle's wrapper and the typed header to match the
// original's code: a union with the loader's raw bytes changes cache_copy_advance. The #define gives it the name
// s_cache_file, under which cache_file_table.h looks for it.
#define s_cache_file_copy_view s_cache_file
struct s_cache_file_copy_view
{
	s_file_handle handle;
	s_copy_header_view header;
};
#undef s_cache_file_copy_view

#include "cache_file_table.h"

s_cache_copy_globals g_cache_copy_globals;

/* The priorities of a copy's file operations among those of the whole game. A higher one runs first (async.h). */
enum
{
	_cache_copy_io_priority_lowest = 0,
	_cache_copy_io_priority_usual = 2
};

/* The two tables give the file operation priority and buffer size in bytes for each request priority
   (e_map_copy_priority). The first entry is for background copies, such as the next level.
   These use the lowest file operation priority and a 256 KiB buffer.
   All other priorities use 1 MiB. Whatever the request, the final header is written at the lowest
   priority and the source file is closed at k_async_priority_waited_for. */
long const g_cache_copy_io_priority_table[k_map_copy_priority_count] = {_cache_copy_io_priority_lowest,
	_cache_copy_io_priority_usual, _cache_copy_io_priority_usual, _cache_copy_io_priority_usual,
	_cache_copy_io_priority_usual, _cache_copy_io_priority_usual, _cache_copy_io_priority_usual};
long const g_cache_copy_buffer_size_table[k_map_copy_priority_count] = {0x40000, 0x100000, 0x100000, 0x100000,
	0x100000, 0x100000, 0x100000};

// Takes one step of the copy and returns true if the step detects no failure, even when the copier is idle.
// Waiting for a slot or buffer repeats the same step without counting a failure.
// A failed step records the failure against the map, starts cleanup and returns false.
// After a failure, cleanup requests another copy unless the map has failed too often.
// A successful copy clears the failure record. A canceled copy gets no retry.
// @retail 0x2141f0
bool cache_copy_advance(void)
{
	long io_priority = g_cache_copy_io_priority_table[g_cache_copy_globals.requests[_cache_copy_request_current].priority];
	long state = g_cache_copy_globals.state;
	bool success = true;

	switch (state)
	{
	case _cache_copy_state_idle:
		/* Take the waiting request unless the map is already cached or has failed too often.
		   Clear the waiting request either way. */
		if (g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name[0] &&
			!cache_copy_has_failed(g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name) &&
			map_location_get(g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name) != _map_location_cached)
		{
			// The request stores the text of an s_map_name directly.
			((s_map_name const *)g_cache_copy_globals.requests[_cache_copy_request_waiting].map_name)->
				map_file_path_get(g_cache_copy_globals.path);
			g_cache_copy_globals.requests[_cache_copy_request_current] =
				g_cache_copy_globals.requests[_cache_copy_request_waiting];
			state = _cache_copy_state_open_map;
		}
		memset(&g_cache_copy_globals.requests[_cache_copy_request_waiting], 0,
			sizeof(g_cache_copy_globals.requests[_cache_copy_request_waiting]));
		g_cache_copy_globals.result = _cache_copy_result_none;
		break;
	case _cache_copy_state_open_map:
		g_cache_copy_globals.task = async_open_queue_task(g_cache_copy_globals.path, _async_file_access_read,
			_async_file_open_existing, _async_file_flag_no_buffering, _async_category_map_copy, io_priority,
			&g_cache_copy_globals.file, &g_cache_copy_globals.done);
		state = _cache_copy_state_map_opened;
		break;
	case _cache_copy_state_map_opened:
		success = g_cache_copy_globals.file.handle != INVALID_HANDLE_VALUE;
		state = _cache_copy_state_read_header;
		break;
	case _cache_copy_state_read_header:
		memset(&g_cache_copy_globals.header, 0, sizeof(g_cache_copy_globals.header));
		g_cache_copy_globals.task = async_read_queue_task(g_cache_copy_globals.file, &g_cache_copy_globals.header,
			sizeof(s_cache_header), 0, _async_category_map_copy, io_priority, &g_cache_copy_globals.transfer_size,
			&g_cache_copy_globals.done);
		state = _cache_copy_state_check_header;
		break;
	case _cache_copy_state_check_header:
		{
			file_ref_clock_time(&g_cache_copy_globals.header.copy_time);
			strncpy(g_cache_copy_globals.header.map_file_path, g_cache_copy_globals.path, sizeof(g_cache_copy_globals.header.map_file_path));
			g_cache_copy_globals.header.map_file_path[sizeof(g_cache_copy_globals.header.map_file_path) - 1] = 0;
			// Verification reads the same header through the map loader's view.
			success = g_cache_copy_globals.transfer_size == sizeof(s_cache_header) &&
				cache_header_verify((s_cache_header const *)&g_cache_copy_globals.header);
			if (success)
			{
				/* the shared maps in the cache must be the ones that this map was made with */
				for (long type = 0; type < k_map_dependency_count; type++)
				{
					if (g_cache_copy_globals.header.dependencies_required[type])
					{
						long slot = cache_file_slot_from_type(type);

						if (!g_cache_file_table.files[slot].header.map_file_path[0] ||
							CompareFileTime(&g_cache_file_table.files[slot].header.source_time,
								&g_cache_copy_globals.header.dependency_times[type]) != 0)
						{
							success = false;
						}
					}
				}
			}
			state = _cache_copy_state_get_size;
		}
		break;
	case _cache_copy_state_get_size:
		// The file worker takes a plain dword pointer to the volatile progress field.
		g_cache_copy_globals.task = async_size_queue_task(g_cache_copy_globals.file, _async_category_map_copy,
			io_priority, (dword *)&g_cache_copy_globals.progress.total, &g_cache_copy_globals.done);
		state = _cache_copy_state_check_size;
		break;
	case _cache_copy_state_check_size:
		{
			bool size_known = g_cache_copy_globals.progress.total != (dword)NONE;
			success = size_known && g_cache_copy_globals.progress.total > sizeof(s_cache_header);
		}
		g_cache_copy_globals.checksum = 0;
		state = _cache_copy_state_choose_slot;
		break;
	case _cache_copy_state_choose_slot:
		{
			long slot = cache_file_choose_slot(g_cache_copy_globals.header.type, g_cache_copy_globals.header.size);
			if (slot != NONE)
			{
				s_cache_file *file = &g_cache_file_table.files[slot];

				g_cache_copy_globals.slot = slot;
				/* Invalidate the old map on disk before overwriting its data. The new header goes in last. */
				memset(&file->header, 0, sizeof(file->header));
				g_cache_copy_globals.task = async_write_queue_task_no_flush(file->handle, &file->header,
					sizeof(s_cache_header), 0, _async_category_map_copy, io_priority,
					&g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
				state = _cache_copy_state_header_cleared;
			}
		}
		break;
	case _cache_copy_state_header_cleared:
		success = g_cache_copy_globals.transfer_size == sizeof(s_cache_header);
		state = _cache_copy_state_flush_cleared_header;
		break;
	case _cache_copy_state_flush_cleared_header:
		{
			s_cache_file *file = &g_cache_file_table.files[g_cache_copy_globals.slot];

			g_cache_copy_globals.task = async_flush_queue_task(file->handle, _async_category_map_copy, io_priority,
				&g_cache_copy_globals.done);
		}
		state = _cache_copy_state_begin_data;
		break;
	case _cache_copy_state_begin_data:
		/* Progress includes the header. The data copy and its checksum both start just past it. */
		g_cache_copy_globals.transfer_size = 0;
		g_cache_copy_globals.progress.completed = sizeof(s_cache_header);
		state = _cache_copy_state_copy_piece;
		break;
	case _cache_copy_state_copy_piece:
		// The texture cache lends the copier a buffer and stores its address as a long.
		cache_copy_buffer_resize(
			g_cache_copy_buffer_size_table[g_cache_copy_globals.requests[_cache_copy_request_current].priority]);
		if (g_cache_copy_globals.buffer)
		{
			long remaining = g_cache_copy_globals.progress.total - g_cache_copy_globals.progress.completed;
			long chunk = g_cache_copy_globals.buffer_size <= remaining ? g_cache_copy_globals.buffer_size : remaining;
			g_cache_copy_globals.chunk_size = chunk;
			g_cache_copy_globals.task = async_copy_range_queue_task(g_cache_copy_globals.file,
				g_cache_file_table.files[g_cache_copy_globals.slot].handle, (void *)g_cache_copy_globals.buffer,
				chunk, g_cache_copy_globals.progress.completed, g_cache_copy_globals.progress.completed,
				_async_category_map_copy, io_priority, &g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
			state = _cache_copy_state_piece_copied;
		}
		else
		{
			state = _cache_copy_state_copy_piece;
		}
		break;
	case _cache_copy_state_piece_copied:
		success = (dword)g_cache_copy_globals.chunk_size == g_cache_copy_globals.transfer_size;
		g_cache_copy_globals.checksum ^= checksum_buffer_mmx((void const *)g_cache_copy_globals.buffer,
			g_cache_copy_globals.transfer_size);
		if (success)
		{
			g_cache_copy_globals.progress.completed += g_cache_copy_globals.transfer_size;
			if ((dword)g_cache_copy_globals.progress.completed >= g_cache_copy_globals.progress.total)
			{
				success = g_cache_copy_globals.checksum == g_cache_copy_globals.header.checksum;
				state = _cache_copy_state_flush_data;
			}
			else
			{
				state = _cache_copy_state_copy_piece;
			}
		}
		/* the texture cache wants the buffer back */
		if (g_cache_copy_globals.reclaim_requested)
		{
			cache_copy_buffer_release();
			g_cache_copy_globals.reclaim_requested = false;
		}
		break;
	case _cache_copy_state_flush_data:
		{
			s_cache_file *file = &g_cache_file_table.files[g_cache_copy_globals.slot];

			g_cache_copy_globals.task = async_flush_queue_task(file->handle, _async_category_map_copy, io_priority,
				&g_cache_copy_globals.done);
		}
		state = _cache_copy_state_write_header;
		break;
	case _cache_copy_state_write_header:
		{
			s_cache_file *file = &g_cache_file_table.files[g_cache_copy_globals.slot];
			file_ref_clock_time(&g_cache_copy_globals.header.copy_time);
			g_cache_copy_globals.task = async_write_queue_task_no_flush(file->handle, &g_cache_copy_globals.header,
				sizeof(s_cache_header), 0, _async_category_map_copy, _cache_copy_io_priority_lowest,
				&g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
			state = _cache_copy_state_header_written;
		}
		break;
	case _cache_copy_state_header_written:
		success = g_cache_copy_globals.transfer_size == sizeof(s_cache_header);
		state = _cache_copy_state_finished;
		break;
	case _cache_copy_state_finished:
		memcpy(&g_cache_file_table.files[g_cache_copy_globals.slot].header, &g_cache_copy_globals.header,
			sizeof(g_cache_copy_globals.header));
		memset(&g_cache_copy_globals.header, 0, sizeof(g_cache_copy_globals.header));
		g_cache_copy_globals.result = _cache_copy_result_finished;
		state = _cache_copy_state_clean_up;
		break;
	case _cache_copy_state_clean_up:
		state = _cache_copy_state_close_map;
		break;
	case _cache_copy_state_close_map:
		if (g_cache_copy_globals.file.handle != INVALID_HANDLE_VALUE)
		{
			g_cache_copy_globals.task = async_close_queue_task(g_cache_copy_globals.file, _async_category_map_slots,
				k_async_priority_waited_for, &g_cache_copy_globals.done);
		}
		state = _cache_copy_state_end;
		break;
	case _cache_copy_state_end:
		{
			/* forget this copy, and ask for it again if it failed */
			s_cache_copy_request request = g_cache_copy_globals.requests[_cache_copy_request_current];

			cache_copy_buffer_release();
			g_cache_copy_globals.slot = NONE;
			memset(&g_cache_copy_globals.header, 0, sizeof(g_cache_copy_globals.header));
			memset(&g_cache_copy_globals.requests[_cache_copy_request_current], 0,
				sizeof(g_cache_copy_globals.requests[_cache_copy_request_current]));
			g_cache_copy_globals.path[0] = 0;
			g_cache_copy_globals.file.handle = INVALID_HANDLE_VALUE;
			switch (g_cache_copy_globals.result)
			{
			case _cache_copy_result_finished:
				cache_copy_forget(request.map_name);
				break;
			case _cache_copy_result_failed:
				if (!cache_copy_has_failed(request.map_name))
				{
					map_copy_request(request.map_name, request.priority);
				}
				break;
			}
			state = _cache_copy_state_idle;
		}
		break;
	default:
		__assume(0);
	}
	/* go on, or note the failure and clean up */
	if (success)
	{
		g_cache_copy_globals.state = state;
	}
	else
	{
		cache_copy_record_failure(g_cache_copy_globals.path);
		g_cache_copy_globals.state = _cache_copy_state_clean_up;
		g_cache_copy_globals.result = _cache_copy_result_failed;
	}
	return success;
}
