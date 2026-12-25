/* The memory of the game state and its two saved copies, each in a cache file of its own
   (game_state_cache.cpp). */

#ifndef GAME_STATE_CACHE_H
#define GAME_STATE_CACHE_H

#include "job_queue.h"
#include <stddef.h>

struct s_game_state_cache
{
	dword memory;                /* the address of the game state */
	long size;
	long lock;                   /* the borrowed copy that is being written to a file, or 0 */
	bool volatile write_done;    /* set by the thread that does the file work */
	byte unknown_d[0x3];
	dword bytes_written;
	short slot;                  /* the slot written last */
	bool slot_valid[2];          /* whether a slot's file holds a complete copy */
	bool files_open;
	byte unknown_19[0x3];
	s_file_handle files[2];
};

extern s_game_state_cache g_game_state_cache;
typedef char assert_game_state_cache_offset_1c[(offsetof(s_game_state_cache, files) == 0x1c) ? 1 : -1];
typedef char assert_game_state_cache_size[(sizeof(s_game_state_cache) == 0x24) ? 1 : -1];

void __fastcall game_state_cache_files_open(void);

/* Waits for each file to close before requesting the next close, yielding while it waits. */
void __fastcall game_state_cache_files_close(void);

/* The texture cache's release callback for the borrowed memory: waits until the write is done, then gives
   it back. Also called here to finish a write before the next read or write. */
void __stdcall game_state_cache_lock_release(void *address, long user_data);

/* Writes the game state to the cache file of a slot. */
void __fastcall game_state_cache_write(short slot);

/* Reads the game state back from the cache file of a slot and waits for it. False when the slot holds no
   complete copy or the read comes back short. */
bool __fastcall game_state_cache_read(short slot);

extern bool g_game_state_cache_allocated;

#endif
