// @flags /O2 /Ob1 /arch:SSE /Gr
/* Waits for reads from the cache files, the copies of maps on the hard disk, and deletes such files. */

#include "base_definitions.h"
#include "async.h"
#include <xtl.h>
#include "cache_file_cleanup.h"
#include "cache_file_slots.h"
#include "string_format_and_virtual_memory.h"

enum { k_cache_file_path_capacity = 0x100 };

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

// Waits for each kind of read from the current map to end, in turn. Earlier categories are not checked again.
// @retail 0x213890
void cache_files_wait_for_reads(void)
{
	long categories[] =
	{
		_async_category_map_tags,
		_async_category_textures,
		_async_category_geometry,
		_async_category_sounds,
		_async_category_animations
	};

	for (long i = 0; i < NUMBEROF(categories); i++)
	{
		while (async_category_has_tasks(categories[i]))
			SwitchToThread();
	}
}

// Deletes the cache files of the slots from first up to but not including last. Each slot is tried on both
// drives that hold cache files. The last error is cleared unconditionally after the loop.
// @retail 0x2138f0
void __stdcall cache_files_delete_range(long first, long last)
{
	// Taking the address keeps the upper bound on the stack.
	(void)&last;
	char path[k_cache_file_path_capacity];
	for (long index = first; index < last; index++)
	{
		string_format_bounded(path, sizeof(path), "%scache%03d%s", "z:\\", index, g_map_slot_suffix);
		DeleteFileA(path);
		string_format_bounded(path, sizeof(path), "%scache%03d%s", "n:\\", index, g_map_slot_suffix);
		DeleteFileA(path);
	}
	SetLastError(0);
}
