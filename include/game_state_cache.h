/* The game keeps two checkpoints in separate cache files. A background write uses a copy of the game state
   borrowed from the texture cache. */

#ifndef GAME_STATE_CACHE_H
#define GAME_STATE_CACHE_H

#include "job_queue.h"
#include "game_state_memory.h"
#include "layout_checks.h"

/* The checkpoint manager tracks the live state, the pending write and the two files here. */
struct s_game_state_cache
{
	dword memory;                /* the address of the game state */
	long size;                   /* bytes of CPU and GPU data together */
	long lock;                   /* address of the borrowed copy being written, or 0 */
	bool volatile write_done;    /* set by the thread that does the file work */
	byte unknown_d[0x3];
	dword bytes_written;
	short slot;                  /* destination of the latest write, including one in progress */
	bool slot_valid[k_checkpoint_slot_count];  /* whether a slot's file holds a complete copy */
	bool files_open_attempted;  /* set even on failure */
	byte unknown_19[0x3];
	s_file_handle files[k_checkpoint_slot_count];
};

CHECK_OFFSET(s_game_state_cache, files, 0x1c);
CHECK_SIZE(s_game_state_cache, 0x24);

extern s_game_state_cache g_game_state_cache;
extern bool g_game_state_cache_allocation_attempted;

/* Opens or creates both files and waits for each open and resize. */
void __fastcall game_state_cache_files_open(void);

/* Waits for each file to close before requesting the next close, yielding while it waits. */
void __fastcall game_state_cache_files_close(void);

/* Waits for the pending write, checks the byte count and returns the borrowed memory to the texture
   cache. Uses g_game_state_cache.lock and ignores both callback arguments. Does nothing without a lock. */
void __stdcall game_state_cache_lock_release(void *address, long user_data);

/* Writes a checkpoint to the selected slot. Waits for any previous write first and marks the
   destination invalid until the whole copy is written. If the texture cache cannot lend space,
   writes directly from game memory and waits for completion. */
void __fastcall game_state_cache_write(short slot);

/* Reads the selected checkpoint and returns true if the slot is marked valid and the byte count
   equals the full state size. Waits for any pending write first. The console reads into the live
   game state. The port reads into the caller's buffer. An invalid slot or a short read gives false. */
#if GAME_BUILD /* The port reads into memory beside the running game, which stays whole when the read fails. */
bool __fastcall game_state_cache_read(short slot, void *memory);
#else
bool __fastcall game_state_cache_read(short slot);
#endif

#endif
