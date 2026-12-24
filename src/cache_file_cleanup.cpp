// @flags /O2 /Ob1 /arch:SSE /Gr
/* CACHE_FILE_CLEANUP.CPP: waits for the cache file reads queued on the
   asynchronous task queue to finish. Decompiled by lane L for the cache file
   code (map_tags_and_load_progress.cpp). */

#include "base_definitions.h"
#include "async.h"
#include <xtl.h>

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

// Waits for all map read queues to finish before the current cache file is released.
// @retail 0x213890
void cache_files_wait_for_reads(void)
{
	long categories[] = { 2, 3, 4, 5, 6 };

	for (long i = 0; i < NUMBEROF(categories); i++)
	{
		while (async_category_has_tasks(categories[i]))
			SwitchToThread();
	}
}

extern char const *g_map_slot_suffix;
char *string_format_bounded(char *buffer, long maximum_count, const char *format, ...);

// Deletes cache files on both drives from the first slot up to but excluding the last.
// @retail 0x2138f0
void __stdcall cache_files_delete_range(long first, long last)
{
	(void)&last;
	char path[0x100];
	for (long index = first; index < last; index++)
	{
		string_format_bounded(path, sizeof(path), "%scache%03d%s", "z:\\", index, g_map_slot_suffix);
		DeleteFileA(path);
		string_format_bounded(path, sizeof(path), "%scache%03d%s", "n:\\", index, g_map_slot_suffix);
		DeleteFileA(path);
	}
	SetLastError(0);
}
