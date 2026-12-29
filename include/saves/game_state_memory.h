/* Checkpoints, player profiles and core files save the same block of game memory.
   Its header identifies the map and records the memory layout needed to restore the game. */

#ifndef GAME_STATE_MEMORY_H
#define GAME_STATE_MEMORY_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "data_array.h"
#include "map_file_path.h"
#include "game_option_records.h"

/* The header and game data grow from the start of the block. Video allocations grow from the end. */
enum
{
	k_state_alignment_mask = 3, /* CPU allocations round up to a dword. */
	k_checkpoint_slot_count = 2,
	k_game_state_cpu_bytes = 0x3be000,
	k_game_state_video_bytes = 0x40000,
	k_game_state_size = k_game_state_cpu_bytes + k_game_state_video_bytes,
	k_game_state_version_capacity = 0x20,
	k_saved_game_options_words = sizeof(s_game_options) / sizeof(long)
};

struct s_saved_game_file_task_view;

/* The header at the start of the game state block, which is saved with it.
   The game fills in the header at map start and updates loaded_level_part when the loaded
   part of the level (the structure BSP) changes.
   The menu reads the level and difficulty in session_options through s_saved_game_header.
   A saved state contains pointers, so its address and allocation checksum must match the live state. */
struct s_saved_state_header
{
	long checksum; /* CRC of the allocation sizes in order */
	long base_address;
	char map_name[k_cache_map_path_capacity]; /* full name from the map header */
	char version[k_game_state_version_capacity]; /* game build string */
	dword map_identifier;
	dword unknown12c;
	union
	{
		long session_options[k_saved_game_options_words]; /* copied in full at map start */
		s_game_options options;
	};
	short loaded_level_part; /* structure BSP to load before restoring the state */
	byte unknown124a[0x1288 - 0x124a];
};
CHECK_SIZE(s_saved_state_header, 0x1288);
CHECK_OFFSET(s_saved_state_header, session_options, 0x130);
CHECK_OFFSET(s_saved_state_header, options, 0x130);
CHECK_OFFSET(s_saved_state_header, loaded_level_part, 0x1248);

/* The game keeps both checkpoint headers and the allocation counters outside the block being saved.
   The cache's slot_valid flags record which files were written in full. */
struct s_game_state_globals
{
	bool initialized;
	bool has_started_map; /* set at map start and kept until the game releases storage */
	bool has_selected_save; /* a checkpoint has been selected, possibly still being written */
	bool has_previous_save; /* The other slot was selected earlier, even if its write failed.
	                           Switching to the older checkpoint clears this flag. */
	short slot; /* selected checkpoint, 0 or 1 */
	short unknown6;
	s_saved_state_header saved_headers[k_checkpoint_slot_count];
	dword last_save_tick;
	/* Counts consecutive revert countdowns that start less than eight game seconds after the save
	   while has_selected_save and has_previous_save are both set. The fifth selects the older
	   checkpoint and retires the newer one. A new save or a countdown that fails either condition
	   resets the count. A failed write still counts as a selection. */
	short quick_revert_count;
	byte *base_address;
	long cpu_allocation_size; /* bytes reserved from the start */
	long video_bytes_allocated; /* bytes reserved from the end */
	dword allocation_size_checksum; /* copied into the header at map start */
	long last_loaded_tick; /* tick restored by the last load, or NONE before the first load on this map */
	s_saved_state_header *header; /* live header at base_address */
	bool was_loaded_from_profile; /* cleared when a player view no longer needs to wait for geometry */
	long unknown253c;
};
CHECK_SIZE(s_game_state_globals, 0x2540);
CHECK_OFFSET(s_game_state_globals, was_loaded_from_profile, 0x2538);

extern s_game_state_globals g_game_state_globals;

/* Gives data arrays their storage in the game state. It lasts as long as the block, so deallocate does nothing. */
class c_game_state_allocator : public c_data_allocator
{
public:
	/* Reserves size bytes rounded up to a multiple of four, just like game_state_reserve_block. */
	virtual void *allocate(long size);
	virtual void deallocate(void *block) { }
};

/* Returns the address header_size bytes into the saved buffer, or NULL for a null buffer. */
static inline void const *buffer_after_header(void const *buffer, long header_size)
{
	return buffer ? (char const *)buffer + header_size : 0;
}

/* Returns the next block of CPU memory and adds its size in bytes, rounded up to a multiple of four,
   to the layout checksum. The caller must leave enough room. The allocator ignores name and type. */
void *game_state_reserve_block(char const *name, char const *type, long size);

/* Returns size bytes aligned to a multiple of 2^alignment_bits bytes. Reserves one extra alignment
   interval before rounding the address up. The allocator ignores name and type. */
void *game_state_malloc_aligned(char const *name, char const *type, long size, long alignment_bits);

/* Sets up game state memory and both checkpoint files. Runs only on first use.
   Clears the game state and reserves the header and allocator even if a file cannot be opened
   or resized. */
void game_state_allocate_storage(void);

/* Closes both checkpoint files and clears the game state globals. Does nothing before
   initialization. The memory itself stays allocated. */
void game_state_release_storage(void);

/* Selects the other slot and writes a checkpoint there, keeping the old one for quick reverts.
   Waits for any previous write and, if the texture cache cannot lend space for a copy, for this write too. */
void __fastcall game_state_write_next_copy(void);

/* The revert_flags of game_state_restore_selected_save: what keeps playing while a checkpoint comes back. */
enum
{
	k_revert_without_sounds = 0,
	k_revert_keep_sounds_flag = 1,  /* ordinary music, and loops with separate front and rear effect levels */
	_revert_keep_cinematic_music_bit = 1
};
#define k_revert_keep_cinematic_music_flag 2  /* Cinematic music needs both flags. */

/* Restores the selected checkpoint or requests a map restart if any check before the read fails.
   The console retries until the header matches. Even a short read can leave a matching header.
   The port requires a complete read with a matching header. After five failures it requests the main menu. */
void __fastcall game_state_restore_selected_save(dword revert_flags);

/* Reads the saved game for this profile file index. A compatible header resets the network session.
   If the running game's options match, the game tries to switch to the saved part of the level (the structure BSP).
   If the switch succeeds and the headers match, the game rebinds local players and writes a checkpoint.
   The console does this even if the full read fails. The port requires a successful full read
   before checking the header. */
void __fastcall game_state_load_from_profile(long profile_index);

/* Restores a game from a core file. Appends .bin to name and looks in d:\core unless given an absolute
   drive path. A compatible header starts the saved game locally if needed. Only that startup path
   requests the main menu if startup, the BSP change or the header comparison fails.
   If the full read then fails, the console still runs the load callbacks. The port skips them and
   requests the main menu even if the game was already running. */
void __fastcall game_state_restore_from_core_file(char const *name);

/* Saves the game state to the player's profile after trying to restore the selected checkpoint.
   Runs only in a solo campaign. Saves even if the restore requests a restart.
   The background write reports completion through task. Without room for a copy, the game waits for
   the write and updates task only on success. */
void __fastcall game_state_save_to_profile(s_saved_game_file_task_view *task);

#endif
