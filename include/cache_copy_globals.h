/* The state of the copy of a map from the disc into one of the cache files on the hard disk
   (g_cache_copy_globals, 0xb40 bytes). One map is copied at a time, and one more can wait. */
#ifndef CACHE_COPY_GLOBALS_H
#define CACHE_COPY_GLOBALS_H

#include "base_definitions.h"
#include <stddef.h>
#include <xtl.h>
#include "job_queue.h"

/* A waiting request can stop the current copy if its priority is equal or higher. */
struct s_cache_copy_request
{
	char map_name[256];
	long priority;
};

/* Progress counts bytes from the start of the file, including the 0x800 bytes reserved for the header. */
struct s_cache_copy_progress
{
	long completed;
	volatile dword total;
};

/* The parts of a map's header that the copy uses. path and last_used are filled in by the copy. The three
   dependencies are the main menu, shared and campaign shared maps: a map that requires one names the
   source_time that its cache file must have. */
struct s_copy_header_view
{
	long signature;
	long version;
	long size;
	byte unknown00c[0x20 - 0xc];
	char path[256];
	byte unknown120[0x20];
	short type;
	byte unknown142[0x14c - 0x142];
	FILETIME last_used;
	byte unknown154[0x174 - 0x154];
	bool dependencies_required[3];
	byte unknown177;
	FILETIME source_time;
	FILETIME dependency_times[3];
	byte unknown198[0x2d0 - 0x198];
	dword checksum;
	byte unknown2d4[0x800 - 0x2d4];
};

/* task is the number of the last file operation, and done turns true when it has finished. state is the step
   of cache_copy_advance, and slot the cache file that is written. result is 1 for a finished copy, 2 for one
   that was stopped and 3 for one that failed. buffer is borrowed from the texture cache, whose callback sets
   reclaim_requested to get it back. The checksum excludes the header. */
struct s_cache_copy_globals
{
	s_copy_header_view header;
	dword transfer_size;
	long chunk_size;
	s_cache_copy_progress progress;
	long task;
	long state;
	long result;
	bool done;
	byte unknown81d[3];
	long slot;
	s_file_handle file;
	long buffer;
	long buffer_size;
	bool reclaim_requested;
	char path[0x103];
	/* the map being copied and the map waiting to be */
	s_cache_copy_request requests[2];
	dword checksum;
};

typedef char assert_cache_copy_globals_state[offsetof(s_cache_copy_globals, state) == 0x814 ? 1 : -1];
typedef char assert_cache_copy_globals_path[offsetof(s_cache_copy_globals, path) == 0x831 ? 1 : -1];
typedef char assert_cache_copy_globals_requests[offsetof(s_cache_copy_globals, requests) == 0x934 ? 1 : -1];
typedef char assert_cache_copy_globals_size[sizeof(s_cache_copy_globals) == 0xb40 ? 1 : -1];

extern s_cache_copy_globals g_cache_copy_globals;

#endif
