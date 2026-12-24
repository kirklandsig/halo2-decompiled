/* The game state: one block of memory with everything that a saved game keeps, and the allocator that hands
   it out piece by piece while the game's subsystems start. The block begins with a header that identifies
   the save. */

#ifndef GAME_STATE_MEMORY_H
#define GAME_STATE_MEMORY_H

/* the header at the start of the game state (0x1288 bytes) */
struct s_arena_header
{
	long checksum;                /* over the sizes of all allocations; a save must have the same */
	long base_address;            /* where the game state is in memory; a save must have the same */
	char map_name[0x100];
	char version[0x20];
	dword map_identifier;
	dword unknown12c;
	long session_options[0x446];  /* The saved session options occupy 0x1118 bytes. */
	short loaded_level_part;      /* the index of the loaded structure BSP */
	byte unknown124a[0x1288 - 0x124a];
};

/* The globals of the game state (game_state_globals, 0x2540 bytes): the two saves and the allocator. */
struct s_game_state_globals
{
	bool initialized;
	bool flag1;
	bool has_valid_save;
	bool has_previous_save;
	short slot;                        /* The fifth quick revert switches the selected slot (0 or 1). */
	short unknown6;
	s_arena_header saved_headers[2];   /* the header of the save in each slot */
	dword time;                        /* the game time of the last save, in ticks */
	short counter;                     /* the quick reverts to that save (game_state_rollback_done) */
	byte *base_address;
	long cpu_allocation_size;          /* the bytes handed out from the start of the game state */
	long video_bytes_allocated;        /* the bytes handed out from its end */
	dword allocation_size_checksum;
	long game_time;                    /* the game time right after the last load, or -1 */
	s_arena_header *arena;             /* the header at the start of the game state */
	bool was_loaded_from_profile;        /* A profile load sets this until the next map. */
	long unknown253c;
};

/* the part of a saved buffer after its header, or null without a buffer */
static inline void const *buffer_after_header(void const *buffer, long header_size)
{
	return buffer ? (char const *)buffer + header_size : 0;
}

void *game_state_reserve_block(char const *name, char const *type, long size);
void *game_state_malloc_aligned(char const *name, char const *type, long size, long alignment_bits);

#include "data_array.h"
#include "allocator_storage.h"

/* The allocator of the data arrays that are kept in the game state. Nothing is ever given back to the game
   state, so deallocate does nothing. */
class c_game_state_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block) { }
};

#endif
