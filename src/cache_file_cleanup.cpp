// @flags /O2 /Ob1 /arch:SSE /Gr
/* Waits for reads from the cache files, the copies of maps on the hard disk, and deletes such files. */

#include "base_definitions.h"
#include "async.h"
#include <xtl.h>

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

// Waits until no read from a map is left on the asynchronous task queue. Reads from maps have the categories
// 2 to 6 there.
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

// Deletes the cache files of the slots from first up to but not including last. Each slot is tried on both
// drives that hold cache files, and the error of a missing file is cleared at the end.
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
