// @flags /O2 /Gr
/* Copies a map from disc to a cache file on the hard disk. When a step queues a file operation,
   the caller waits for it to finish before advancing the copy. */

#include "base_definitions.h"
#include "async.h"
#include "async_write.h"
#include "map_tags_and_load_progress.h"
#include <string.h>
#include "map_file_path.h"
#include "cache_copy_globals.h"

struct s_cache_file
{
	s_file_handle file;
	s_copy_header_view header;
};

#include "cache_file_table.h"

s_cache_copy_globals g_cache_copy_globals;

/* The priority of the file operations and the size of the buffer in bytes, by the priority of the request. */
long const g_cache_copy_io_priority_table[7] = {0, 2, 2, 2, 2, 2, 2};
long const g_cache_copy_buffer_size_table[7] = {0x40000, 0x100000, 0x100000, 0x100000, 0x100000, 0x100000, 0x100000};

bool cache_header_verify(s_cache_header const *header);
void file_ref_clock_time(FILETIME *time);
dword __stdcall checksum_buffer_mmx(void const *buffer, dword buffer_size);
bool cache_copy_complete(char const *map_name);
long map_location_get(char const *map_name);
long cache_file_slot_from_type(long type);
long cache_file_choose_slot(short type, dword size);
void cache_copy_buffer_resize(long size);
void cache_copy_buffer_release(void);
void cache_copy_forget(char const *map_name);
bool map_copy_request(char const *map_name, long priority);
void __stdcall cache_copy_record_use(char const *map_name);

/* The steps of the copy: 0 takes the waiting request, 1 to 4 open the map and check its header and the
   shared maps it needs, 5 and 6 get its size, 7 to 9 choose a cache file and clear its header, 10 to 12 copy
   the data piece by piece, 13 to 16 write the real header, and 17 to 19 close the map and clean up. The
   header is written last, so the file of an unfinished copy has no valid header. */

// Returns false on failure, records it against the map and jumps to cleanup at step 17. Step 19 then
// requests another copy unless three failures are recorded. Waiting for a slot (7) or a buffer (11)
// repeats the same step without counting a failure.
// @retail 0x2141f0
bool cache_copy_advance(void)
{
	long priority = g_cache_copy_io_priority_table[g_cache_copy_globals.requests[0].priority];
	long state = g_cache_copy_globals.state;
	bool success = true;

	switch (state)
	{
	case 0:
		if (g_cache_copy_globals.requests[1].map_name[0] &&
			!cache_copy_complete(g_cache_copy_globals.requests[1].map_name) &&
			map_location_get(g_cache_copy_globals.requests[1].map_name) != 3)
		{
			((s_map_name const *)g_cache_copy_globals.requests[1].map_name)->map_file_path_get(g_cache_copy_globals.path);
			g_cache_copy_globals.requests[0] = g_cache_copy_globals.requests[1];
			state = 1;
		}
		memset(&g_cache_copy_globals.requests[1], 0, sizeof(g_cache_copy_globals.requests[1]));
		g_cache_copy_globals.result = 0;
		break;
	case 1:
		g_cache_copy_globals.task = async_open_queue_task(g_cache_copy_globals.path, 1, 0, 1, 1, priority, &g_cache_copy_globals.file, &g_cache_copy_globals.done);
		state = 2;
		break;
	case 2:
		success = g_cache_copy_globals.file.handle != INVALID_HANDLE_VALUE;
		state = 3;
		break;
	case 3:
		memset(&g_cache_copy_globals.header, 0, sizeof(g_cache_copy_globals.header));
		g_cache_copy_globals.task = async_read_queue_task(g_cache_copy_globals.file, &g_cache_copy_globals.header, 0x800, 0, 1, priority, &g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
		state = 4;
		break;
	case 4:
		{
			file_ref_clock_time(&g_cache_copy_globals.header.last_used);
			strncpy(g_cache_copy_globals.header.path, g_cache_copy_globals.path, 0x100);
			g_cache_copy_globals.header.path[0xff] = 0;
			success = g_cache_copy_globals.transfer_size == 0x800 && cache_header_verify((s_cache_header const *)&g_cache_copy_globals.header);
			if (success)
			{
				for (long type = 0; type < 3; type++)
				{
					if (g_cache_copy_globals.header.dependencies_required[type])
					{
						long slot = cache_file_slot_from_type(type);

						if (!g_cache_file_table.files[slot].header.path[0] ||
							CompareFileTime(&g_cache_file_table.files[slot].header.source_time, &g_cache_copy_globals.header.dependency_times[type]) != 0)
						{
							success = false;
						}
					}
				}
			}
			state = 5;
		}
		break;
	case 5:
		g_cache_copy_globals.task = async_size_queue_task(g_cache_copy_globals.file, 1, priority, (dword *)&g_cache_copy_globals.progress.total, &g_cache_copy_globals.done);
		state = 6;
		break;
	case 6:
		{
			bool size_known = g_cache_copy_globals.progress.total != (dword)NONE;
			success = size_known && g_cache_copy_globals.progress.total > 0x800;
		}
		g_cache_copy_globals.checksum = 0;
		state = 7;
		break;
	case 7:
		{
			long slot = cache_file_choose_slot(g_cache_copy_globals.header.type, g_cache_copy_globals.header.size);
			if (slot != NONE)
			{
				s_cache_file *file = &g_cache_file_table.files[slot];

				g_cache_copy_globals.slot = slot;
				memset(&file->header, 0, sizeof(file->header));
				g_cache_copy_globals.task = function_1a1050_no_flush(file->file, &file->header, 0x800, 0, 1, priority, &g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
				state = 8;
			}
		}
		break;
	case 8:
		success = g_cache_copy_globals.transfer_size == 0x800;
		state = 9;
		break;
	case 9:
		{
			s_cache_file *file = &g_cache_file_table.files[g_cache_copy_globals.slot];

			g_cache_copy_globals.task = async_flush_file(file->file, 1, priority, &g_cache_copy_globals.done);
		}
		state = 10;
		break;
	case 10:
		g_cache_copy_globals.transfer_size = 0;
		g_cache_copy_globals.progress.completed = 0x800;
		state = 11;
		break;
	case 11:
		cache_copy_buffer_resize(g_cache_copy_buffer_size_table[g_cache_copy_globals.requests[0].priority]);
		if (g_cache_copy_globals.buffer)
		{
			long remaining = g_cache_copy_globals.progress.total - g_cache_copy_globals.progress.completed;
			long chunk = g_cache_copy_globals.buffer_size <= remaining ? g_cache_copy_globals.buffer_size : remaining;
			g_cache_copy_globals.chunk_size = chunk;
			g_cache_copy_globals.task = async_copy_position(g_cache_copy_globals.file, g_cache_file_table.files[g_cache_copy_globals.slot].file, (void *)g_cache_copy_globals.buffer,
				chunk, g_cache_copy_globals.progress.completed, g_cache_copy_globals.progress.completed, 1, priority, &g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
			state = 12;
		}
		else
		{
			state = 11;
		}
		break;
	case 12:
		success = (dword)g_cache_copy_globals.chunk_size == g_cache_copy_globals.transfer_size;
		g_cache_copy_globals.checksum ^= checksum_buffer_mmx((void const *)g_cache_copy_globals.buffer, g_cache_copy_globals.transfer_size);
		if (success)
		{
			g_cache_copy_globals.progress.completed += g_cache_copy_globals.transfer_size;
			if ((dword)g_cache_copy_globals.progress.completed >= g_cache_copy_globals.progress.total)
			{
				success = g_cache_copy_globals.checksum == g_cache_copy_globals.header.checksum;
				state = 13;
			}
			else
			{
				state = 11;
			}
		}
		if (g_cache_copy_globals.reclaim_requested)
		{
			cache_copy_buffer_release();
			g_cache_copy_globals.reclaim_requested = false;
		}
		break;
	case 13:
		{
			s_cache_file *file = &g_cache_file_table.files[g_cache_copy_globals.slot];

			g_cache_copy_globals.task = async_flush_file(file->file, 1, priority, &g_cache_copy_globals.done);
		}
		state = 14;
		break;
	case 14:
		{
			s_cache_file *file = &g_cache_file_table.files[g_cache_copy_globals.slot];
			file_ref_clock_time(&g_cache_copy_globals.header.last_used);
			g_cache_copy_globals.task = function_1a1050_no_flush(file->file, &g_cache_copy_globals.header, 0x800, 0, 1, 0, &g_cache_copy_globals.transfer_size, &g_cache_copy_globals.done);
			state = 15;
		}
		break;
	case 15:
		success = g_cache_copy_globals.transfer_size == 0x800;
		state = 16;
		break;
	case 16:
		memcpy(&g_cache_file_table.files[g_cache_copy_globals.slot].header, &g_cache_copy_globals.header, sizeof(g_cache_copy_globals.header));
		memset(&g_cache_copy_globals.header, 0, sizeof(g_cache_copy_globals.header));
		g_cache_copy_globals.result = 1;
		state = 17;
		break;
	case 17:
		state = 18;
		break;
	case 18:
		if (g_cache_copy_globals.file.handle != INVALID_HANDLE_VALUE)
		{
			g_cache_copy_globals.task = async_close_queue_task(g_cache_copy_globals.file, 0, 6, &g_cache_copy_globals.done);
		}
		state = 19;
		break;
	case 19:
		{
			s_cache_copy_request request = g_cache_copy_globals.requests[0];

			cache_copy_buffer_release();
			g_cache_copy_globals.slot = NONE;
			memset(&g_cache_copy_globals.header, 0, sizeof(g_cache_copy_globals.header));
			memset(&g_cache_copy_globals.requests[0], 0, sizeof(g_cache_copy_globals.requests[0]));
			g_cache_copy_globals.path[0] = 0;
			g_cache_copy_globals.file.handle = INVALID_HANDLE_VALUE;
			switch (g_cache_copy_globals.result)
			{
			case 1:
				cache_copy_forget(request.map_name);
				break;
			case 3:
				if (!cache_copy_complete(request.map_name))
				{
					map_copy_request(request.map_name, request.priority);
				}
				break;
			}
			state = 0;
		}
		break;
	default:
		__assume(0);
	}
	if (success)
	{
		g_cache_copy_globals.state = state;
	}
	else
	{
		cache_copy_record_use(g_cache_copy_globals.path);
		g_cache_copy_globals.state = 17;
		g_cache_copy_globals.result = 3;
	}
	return success;
}
