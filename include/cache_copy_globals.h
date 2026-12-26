/* The state of the copy of a map from the disc into one of the cache files on the hard disk
   (g_cache_copy_globals, 0xb40 bytes). One map is copied at a time, and one more can wait. */
#ifndef CACHE_COPY_GLOBALS_H
#define CACHE_COPY_GLOBALS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include <xtl.h>
#include "job_queue.h"
#include "map_types.h"

/* The steps of the copy (cache_copy_advance). A step that has started a file operation hands over to the next one,
   which looks at the result. The real header is written last, so the file of an unfinished copy has none. */
enum e_cache_copy_state
{
	_cache_copy_state_idle,                /* takes the waiting request */
	_cache_copy_state_open_map,
	_cache_copy_state_map_opened,
	_cache_copy_state_read_header,
	_cache_copy_state_check_header,        /* and the shared maps that the map needs */
	_cache_copy_state_get_size,
	_cache_copy_state_check_size,
	_cache_copy_state_choose_slot,         /* and clear the header of its file. Waits until there is a slot. */
	_cache_copy_state_header_cleared,
	_cache_copy_state_flush_cleared_header,
	_cache_copy_state_begin_data,
	_cache_copy_state_copy_piece,          /* waits until there is a buffer */
	_cache_copy_state_piece_copied,
	_cache_copy_state_flush_data,
	_cache_copy_state_write_header,
	_cache_copy_state_header_written,
	_cache_copy_state_finished,
	_cache_copy_state_clean_up,            /* every failure goes on here */
	_cache_copy_state_close_map,
	_cache_copy_state_end                  /* asks for another try after a failure */
};

/* How a copy ended (s_cache_copy_globals::result). */
enum e_cache_copy_result
{
	_cache_copy_result_none,
	_cache_copy_result_finished,
	_cache_copy_result_stopped,            /* for a more important map */
	_cache_copy_result_failed
};

/* The room for the name of a map in the cache: its path in lower case and without the extension. */
enum { k_cached_map_name_length = 256 };

struct s_cache_copy_request
{
	char map_name[k_cached_map_name_length];
	long priority;                         /* an e_map_copy_priority */
};

/* The places of the two requests in s_cache_copy_globals. */
enum e_cache_copy_request
{
	_cache_copy_request_current,
	_cache_copy_request_waiting,

	k_cache_copy_request_count
};

/* Progress counts bytes from the start of the file, including the header. */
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
	char path[k_cached_map_name_length];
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

/* task is the number of the last file operation, and done turns true when it has finished. state is an
   e_cache_copy_state, result an e_cache_copy_result, and slot the cache file that is written. buffer is borrowed
   from the texture cache, whose callback sets reclaim_requested to get it back. The checksum excludes the header. */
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
	s_cache_copy_request requests[k_cache_copy_request_count];
	dword checksum;
};

CHECK_OFFSET(s_cache_copy_globals, state, 0x814);
CHECK_OFFSET(s_cache_copy_globals, path, 0x831);
CHECK_OFFSET(s_cache_copy_globals, requests, 0x934);
CHECK_SIZE(s_cache_copy_globals, 0xb40);

extern s_cache_copy_globals g_cache_copy_globals;

#endif
