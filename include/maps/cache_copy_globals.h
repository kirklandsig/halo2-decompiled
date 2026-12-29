/* The game copies one map at a time from disc to the hard disk and keeps one request waiting.
   A waiting map of equal or higher priority can interrupt the copy. */

#ifndef CACHE_COPY_GLOBALS_H
#define CACHE_COPY_GLOBALS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include <xtl.h>
#include "job_queue.h"
#include "map_tags_and_load_progress.h"

/* After a step queues a file operation, the caller waits for it before calling cache_copy_advance again.
   The copy clears the old header first and writes the new one only after checking the data. */
enum e_cache_copy_state
{
	_cache_copy_state_idle,                /* takes the waiting request */
	_cache_copy_state_open_map,
	_cache_copy_state_map_opened,
	_cache_copy_state_read_header,
	_cache_copy_state_check_header,        /* also checks the required shared maps */
	_cache_copy_state_get_size,
	_cache_copy_state_check_size,
	_cache_copy_state_choose_slot,         /* waits for a slot, then clears its header */
	_cache_copy_state_header_cleared,
	_cache_copy_state_flush_cleared_header,
	_cache_copy_state_begin_data,
	_cache_copy_state_copy_piece,          /* waits until there is a buffer */
	_cache_copy_state_piece_copied,
	_cache_copy_state_flush_data,
	_cache_copy_state_write_header,
	_cache_copy_state_header_written,
	_cache_copy_state_finished,
	_cache_copy_state_clean_up,            /* also reached after cancellation or failure */
	_cache_copy_state_close_map,
	_cache_copy_state_end                  /* after a failure below k_maximum_map_copy_failures, requests the map again */
};

/* How a copy ended (s_cache_copy_globals::result). */
enum e_cache_copy_result
{
	_cache_copy_result_none,
	_cache_copy_result_finished,
	_cache_copy_result_stopped,            /* cancelled without counting a failure */
	_cache_copy_result_failed
};

/* Indices in s_cache_copy_globals::requests. */
enum e_cache_copy_request
{
	_cache_copy_request_current,
	_cache_copy_request_waiting,

	k_cache_copy_request_count
};

enum
{
	/* k_cache_map_path_capacity plus three padding bytes to align requests. */
	k_cache_copy_path_bytes = 0x103
};

/* A request in the current or waiting slot. An empty path marks a free slot. */
struct s_cache_copy_request
{
	char map_name[k_cache_map_path_capacity]; /* lowercase path, including .map unless truncated */
	long priority; /* e_map_copy_priority */
};
CHECK_SIZE(s_cache_copy_request, 0x104);

/* The active copy reports progress to the loading screen in bytes, including the header. */
struct s_cache_copy_progress
{
	long completed; /* offset of the next piece */
	volatile dword total; /* source file size, or NONE if the size query failed */
};
CHECK_SIZE(s_cache_copy_progress, 8);

/* The copy reads s_cache_header through this view and fills in map_file_path and copy_time.
   Each required map's source_time must match its entry in dependency_times, indexed by e_map_dependency. */
struct s_copy_header_view
{
	long header_signature;
	long version;
	long size; /* file size in bytes used to choose a slot */
	byte unknown00c[0x20 - 0xc];
	char map_file_path[k_cache_map_path_capacity];
	byte build_version[k_cache_build_version_capacity];
	short type; /* e_map_type */
	byte unknown142[0x14c - 0x142];
	FILETIME copy_time;
	byte unknown154[0x174 - 0x154];
	bool dependencies_required[k_map_dependency_count];
	byte unknown177;
	FILETIME source_time;
	FILETIME dependency_times[k_map_dependency_count];
	byte unknown198[0x2d0 - 0x198];
	dword checksum; /* expected checksum of the data after the header */
	byte unknown2d4[sizeof(s_cache_header) - 0x2d4];
};
CHECK_SIZE(s_copy_header_view, sizeof(s_cache_header));
CHECK_OFFSET(s_copy_header_view, build_version, offsetof(s_cache_header, build_version));
CHECK_OFFSET(s_copy_header_view, checksum, offsetof(s_cache_header, checksum));

/* cache_copy_advance keeps the source file, destination slot and outstanding operation here.
   The file worker sets done when the operation finishes. */
struct s_cache_copy_globals
{
	s_copy_header_view header;
	dword transfer_size; /* bytes actually read, written or copied */
	long chunk_size; /* bytes requested for this piece */
	s_cache_copy_progress progress;
	long task; /* last file task, initially NONE */
	long state; /* e_cache_copy_state */
	long result; /* e_cache_copy_result */
	bool done;
	byte unknown81d[3];
	long slot; /* destination in g_cache_file_table, or NONE before selection and after cleanup */
	s_file_handle file; /* source map */
	long buffer; /* address borrowed from the texture cache, or zero */
	long buffer_size; /* bytes */
	bool reclaim_requested; /* the texture cache wants its buffer back after this piece */
	char path[k_cache_copy_path_bytes]; /* source path of the current copy */
	s_cache_copy_request requests[k_cache_copy_request_count];
	dword checksum; /* running XOR of the checksums of the pieces after the header */
};

CHECK_OFFSET(s_cache_copy_globals, state, 0x814);
CHECK_OFFSET(s_cache_copy_globals, path, 0x831);
CHECK_OFFSET(s_cache_copy_globals, requests, 0x934);
CHECK_SIZE(s_cache_copy_globals, 0xb40);

extern s_cache_copy_globals g_cache_copy_globals;

#endif
