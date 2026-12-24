/* GAME_STATE_MEMORY.H: the game state allocator */

#ifndef GAME_STATE_MEMORY_H
#define GAME_STATE_MEMORY_H

/* the header at the start of the game state (0x1288 bytes) */
struct s_arena_header
{
	long checksum;
	long base_address;
	char map_name[0x100];
	char version[0x20];
	dword map_identifier;
	dword unknown12c;
	long session_options[0x446];
	short loaded_level_part;
	byte unknown124a[0x1288 - 0x124a];
};

/* game_state_globals (g_allocator_storage, 0x2540 bytes): two saved copies of the
   header, then the allocator */
struct s_game_state_globals
{
	bool initialized;
	bool flag1;
	bool has_valid_save;
	bool has_previous_save;
	short slot;
	short unknown6;
	s_arena_header saved_headers[2];
	dword time;
	short counter;
	/* Points to the start of the memory block that holds everything a saved game keeps */
	byte *base_address;
	/* Holds how many bytes of the game state have been handed out so far */
	long cpu_allocation_size;
	long video_bytes_allocated;
	/* Holds a checksum of all game state allocation sizes, which tells if a save fits this layout */
	dword allocation_size_checksum;
	long game_time;
	s_arena_header *arena;
	/* Is set after a saved game is loaded, so that geometry in view is requested in the first frames */
	bool was_loaded_from_profile;
	long unknown253c;
};



/* the part of a saved buffer after its header, or no pointer without a buffer */
static inline void const *buffer_after_header(void const *buffer, long header_size)
{
	return buffer ? (char const *)buffer + header_size : 0;
}

void *game_state_reserve_block(char const *name, char const *type, long size);
void *game_state_malloc_aligned(char const *name, char const *type, long size, long alignment_bits);

#include "data_array.h"
#include "allocator_storage.h"

/* the allocator of the data arrays kept in the game state (its vtable is at
   0x453498; the deallocation slot, callback_ignore_argument, is shared with other allocators) */
class c_game_state_allocator : public c_data_allocator
{
public:
	virtual void *allocate(long size);
	virtual void deallocate(void *block) { }
};

#endif
