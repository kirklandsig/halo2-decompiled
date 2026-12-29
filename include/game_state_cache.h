/* The memory of the running game and the two checkpoints that the game keeps in separate cache files.
   A background write uses a copy of the game state in memory borrowed from the texture cache. */

#ifndef GAME_STATE_CACHE_H
#define GAME_STATE_CACHE_H

#include "job_queue.h"
#include "game_state_memory.h"
#include "layout_checks.h"

/* The memory of the live game state, the pending write and the two checkpoint files. */
struct s_game_state_cache
{
	dword memory;                /* the address of the game state */
	long size;                   /* bytes of CPU and GPU data together */
	long borrowed_memory;        /* address of the block lent by the texture cache, which holds the copy being written, or 0 */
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

/* Closes both checkpoint files.
   Waits for each file to close before requesting the next close, yielding while it waits. */
void __fastcall game_state_cache_files_close(void);

/* Waits for the pending write, checks the byte count and returns the borrowed memory to the texture
   cache. Uses g_game_state_cache.borrowed_memory and ignores both callback arguments.
   Does nothing if no memory is borrowed. */
void __stdcall game_state_cache_borrowed_memory_release(void *address, long user_data);

/* Writes a checkpoint to the selected slot. Pass slot 0 or 1.
   Waits for any previous write first and marks the destination invalid until the whole copy
   is written. If the texture cache cannot lend space, writes directly from game memory
   and waits for completion. */
void __fastcall game_state_cache_write(short slot);

/* Reads the selected checkpoint and returns true if the slot is marked valid and the byte count
   equals the full state size. Pass slot 0 or 1. Waits for any pending write first.
   A slot marked invalid or a short read gives false. If the first seek fails, the byte count
   stays uninitialized and the result is unreliable. This reads into the live game state,
   so the PC version does not call it (game_state_read_back.h). */
bool __fastcall game_state_cache_read(short slot);

#endif
