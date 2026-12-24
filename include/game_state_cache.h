#ifndef GAME_STATE_CACHE_H
#define GAME_STATE_CACHE_H

#include "job_queue.h"
#include <stddef.h>

/* the game state's cache-file copies (g_game_state_cache, game_state_cache.cpp): one
   global, so stores into it reload the lock's address */
struct s_game_state_cache
{
	dword memory;
	long size;
	long lock;
	bool volatile write_done;
	byte unknown_d[0x3];
	dword bytes_written;
	short slot;
	bool slot_valid[2];
	bool files_open;
	byte unknown_19[0x3];
	s_file_handle files[2];
};

extern s_game_state_cache g_game_state_cache;
typedef char assert_game_state_cache_offset_1c[(offsetof(s_game_state_cache, files) == 0x1c) ? 1 : -1];
typedef char assert_game_state_cache_size[(sizeof(s_game_state_cache) == 0x24) ? 1 : -1];

#endif
