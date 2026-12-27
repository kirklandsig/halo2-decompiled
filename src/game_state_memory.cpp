// @flags /O2 /arch:SSE /Gr
/* The memory of the game state: one block with everything that a checkpoint has to bring back. The parts of the
   game take their pieces of it at startup, in a fixed order. It is saved here as a checkpoint or to a profile, and
   loaded again from the selected checkpoint, a profile or a core file.
   For checkpoints, start at game_state_write_next_copy and game_state_restore_selected_save. */

#include "base_definitions.h"
#include "vertical_blank_counts.h"
#include "game_state_memory.h"
#include "game_state_cache.h"
#include "crc.h"
#include "loop_allocator.h"
#include "globals.h"
#include "network_session_records.h"
#include "files.h"
#include "texture_cache_allocation_retry.h"
#include "file_search.h"
#include "profile_selection_callbacks.h"
#include "http_connection.h"
#include "version_compatibility.h"
#include "session_options.h"
#include "game_option_records.h"
#include "scenario_structure_change.h"
#include "game_state_modules.h"
#include "party_and_match_sessions.h"
#include "game_state_profile_file.h"
#include "main_map_transitions.h"
#include "main_map_resources.h"
#include "player_slot_state.h"
#include "saved_game_catalog.h"
#include "main_globals.h"
#include "settings_and_options_screens.h"
#include "game_loop.h"
#include "window_manager.h"
#if GAME_BUILD
#include "game_notes.h"
#endif
#include <new>
#include <string.h>

enum
{
	k_save_default_flags = 0,
	k_core_path_capacity = 1024,
	k_revert_without_sounds = 0,
	k_revert_keep_sounds_flag = 1,
	_revert_keep_cinematic_music_bit = 1
};

s_game_state_globals g_game_state_globals;

// Takes a block from the game state, its size rounded up to 4 bytes. The sizes go into a checksum, and a
// saved state is only loaded when its checksum is the same, so that every block is in the same place. The
// name and the type are not used, and a block is never given back.
// @retail 0x123d40
void *game_state_reserve_block(
	char const *name,
	char const *type,
	long size)
{
	long aligned_size = (size + k_state_alignment_mask) & ~k_state_alignment_mask;
	void *result = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;

	g_game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

	return result;
}

// Takes a block whose address is a multiple of 1 << alignment_bits. It reserves that many bytes more than
// asked for, to leave room for moving the start up.
// @retail 0x123d80
void *game_state_malloc_aligned(
	char const *name,
	char const *type,
	long size,
	long alignment_bits)
{
	long alignment = 1 << alignment_bits;
	byte *result = (byte *)game_state_reserve_block(name, type, size + alignment);
	long mask = alignment - 1;

	return (void *)((dword)(result + mask) & ~mask);
}

// Creates a loop allocator in the game state.
// Keep the allocator setup out of line in the original build.
__declspec(noinline) s_loop_allocator *game_state_loop_allocator_new(long size, char const *name);

// Makes a loop allocator in the game state, leaving room after its header to align the first block of the pool.
// @retail 0x123dd0
s_loop_allocator *game_state_loop_allocator_new(long size, char const *name)
{
	s_loop_allocator *loop = (s_loop_allocator *)game_state_reserve_block(name, "loop allocator", size + k_loop_allocator_overhead);

	loop_allocator_initialize(loop, size, name, NULL);
	return loop;
}

// Reserves space for a data array in the game state and returns its address.
// Like game_state_reserve_block, it rounds the size up to four bytes and adds that size
// to the layout checksum.
// @retail 0x124700
void *c_game_state_allocator::allocate(long size)
{
	long aligned_size = (size + k_state_alignment_mask) & ~k_state_alignment_mask;
	void *result = g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;

	g_game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

	return result;
}

// Reserve both parts of the state in one allocation.
void *game_state_cache_allocate(long cpu_size, long gpu_size);

// Reserve the CPU and video blocks together, then open both checkpoint files.
// @retail 0x123b30
void game_state_allocate_storage(void)
{
	if (!g_game_state_globals.initialized)
	{
		g_game_state_globals.allocation_size_checksum = NONE;
		g_game_state_globals.base_address = (byte *)game_state_cache_allocate(k_game_state_cpu_bytes, k_game_state_video_bytes);
		memset(g_game_state_globals.base_address, 0, k_game_state_size);
		game_state_cache_files_open();
		g_game_state_globals.arena = (s_arena_header *)game_state_reserve_block(
			"game state header", "header", sizeof(s_arena_header));
		g_game_state_globals.initialized = true;
		g_game_state_allocator = (c_data_allocator *)game_state_reserve_block(
			"game state allocator", "allocator", sizeof(c_game_state_allocator));
		if (g_game_state_allocator)
		{
			new (g_game_state_allocator) c_game_state_allocator;
		}
	}
}

// Closes the files of the two copies and clears the globals. The memory itself is not freed here.
// @retail 0x123bf0
void game_state_release_storage(void)
{
	if (g_game_state_globals.initialized)
	{
		g_game_state_cache_allocation_attempted = false;
		game_state_cache_files_close();
		memset(&g_game_state_globals, 0, sizeof(g_game_state_globals));
	}
}

// Writes to the other slot so the current checkpoint remains available. Each header stays in memory.
// The first four callbacks prepare the save and the fifth restores physics. Resetting the frame clock
// excludes the time spent here from the next frame.
// @retail 0x123e20
void game_state_write_next_copy(void)
{
	for (short i = 0; i < k_before_save_callback_count; i++)
	{
		g_game_state_module_callback_table[i](k_save_default_flags);
	}
	g_game_state_globals.quick_revert_count = 0;
	g_game_state_globals.last_save_tick = g_game_time_globals->game_time;
	g_game_state_globals.has_previous_save = g_game_state_globals.has_selected_save;
	g_game_state_globals.slot = (g_game_state_globals.slot + 1) % (long)k_checkpoint_slot_count;
	game_state_cache_write(g_game_state_globals.slot);
	// The checkpoint is selected now. The cache's slot_valid flag records whether the write completes in full.
	g_game_state_globals.has_selected_save = true;
	memcpy(&g_game_state_globals.saved_headers[g_game_state_globals.slot], g_game_state_globals.arena, sizeof(s_arena_header));
	g_game_state_module_callback_table[_after_save_callback](k_save_default_flags);
	g_main_time_last_frame_vblank_count = g_vertical_blank_counts.current;
}

// Returns the block borrowed by game_state_save_to_profile to the texture cache once no saved game
// requests remain. The texture cache calls this to reclaim the block. If any request is unfinished,
// the callback leaves the block in place because the write may still read from it.
// @retail 0x124190
void __stdcall game_state_cache_block_release(void *address, long user_data)
{
	if (g_saved_game_request_count <= 0)
	{
		texture_cache_take_back_block((long)address);
	}
}

// A core file holds a whole game state. Its default directory is d:\core.

static inline void file_ref_clear(s_file_location *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = FILE_REFERENCE_SIGNATURE;
	reference->location = NONE;
}

/* Puts a file name at the end of the path, in place of the one it has if the path names a file. */
static inline void file_ref_set_name(s_file_location *reference, char const *name)
{
	if (reference->flags & _file_reference_flag_is_file)
	{
		file_path_string_cut_last_part(reference->path);
	}
	file_path_append_name(reference->path, name);
	reference->flags |= (long)_file_reference_flag_is_file;
}

// Builds the file reference for a core file. Appends .bin to the name and uses d:\core unless
// the name starts with a drive letter followed by a colon and a backslash.
// @retail 0x124490
void game_state_core_get_file(char const *name, s_file_location *reference)
{
	char path[k_core_path_capacity];

	path[0] = 0;
	if (((name[0] >= 'a' && name[0] <= 'z') || (name[0] >= 'A' && name[0] <= 'Z')) && name[1] == ':' && name[2] == '\\')
	{
		csprintf_1024(path, "%s.bin", name);
	}
	else
	{
		csprintf_1024(path, "d:\\core\\%s.bin", name);
	}
	file_ref_clear(reference);
	file_ref_set_name(reference, path);
}

// Tells whether this build can load a saved state. The version, the checksum of the block sizes and the
// address must be the same, as the state holds pointers into itself. The map name must contain a backslash,
// and the session options must be valid.
// @retail 0x124520
bool game_state_header_fits_build(s_arena_header const *header)
{
	bool result = false;

	if (version_is_compatible(header->version) &&
		header->checksum == (long)g_game_state_globals.allocation_size_checksum &&
		header->base_address == (long)g_game_state_globals.base_address)
	{
		long length = strlen(header->map_name);

		if (length && strchr(header->map_name, '\\') && session_options_are_valid((s_game_options const *)header->session_options))
		{
			result = true;
		}
	}
	return result;
}

// Returns true if the first header fits this build, both headers identify the same map and loaded
// part of the level (the structure BSP), and their session options are compatible.
// Checks only the first header against the current build.
// @retail 0x124590
bool game_state_headers_match(s_arena_header const *header, s_arena_header const *other)
{
	bool result = false;

	if (game_state_header_fits_build(header) &&
		!strcmp(other->map_name, header->map_name) &&
		other->map_identifier == header->map_identifier &&
		session_options_match((s_game_options const *)other->session_options,
			(s_game_options const *)header->session_options) &&
		other->loaded_level_part == header->loaded_level_part)
	{
		result = true;
	}
	return result;
}

// Reads the first size bytes of a core file and returns true if it reads all of them.
// Returns false if the file cannot be opened or the read fails or comes back short.
// @retail 0x124640
bool game_state_core_read(char const *name, void *buffer, dword size)
{
	s_file_location reference;
	dword error;
	bool result = false;

	game_state_core_get_file(name, &reference);
	if (file_ref_open(&reference, _file_open_flag_read, &error))
	{
		result = file_ref_read(&reference, size, buffer, false);
		file_ref_close(&reference);
	}
	return result;
}

#if GAME_BUILD
enum { k_checkpoint_read_attempts = 5 };

/* The port reads into a separate buffer so a short read cannot overwrite part of the running game. */
static dword g_state_read_back[k_game_state_size / sizeof(dword)];

/* Returns true once g_state_read_back holds a complete checkpoint with a matching header. */
static bool game_state_read_last_save(s_arena_header const *saved_header)
{
	for (long attempt = 0; attempt < k_checkpoint_read_attempts; attempt++)
	{
		if (game_state_cache_read(g_game_state_globals.slot, g_state_read_back) &&
			game_state_headers_match(saved_header, (s_arena_header const *)g_state_read_back))
			return true;
	}
	return false;
}
#endif

// Restores the selected checkpoint. A failed check before the read requests a level restart.
// The port requests the main menu if none of five attempts reads a full state with a matching header.
// Cinematic music survives only when both sound flags are set.
// @retail 0x123f60
void game_state_restore_selected_save(dword revert_flags)
{
	s_arena_header saved_header;
	if (g_game_state_globals.has_selected_save)
	{
		// Finish any outstanding cache write before checking the selected file.
		short saved_slot = g_game_state_globals.slot;
		if (g_game_state_cache.lock)
			game_state_cache_lock_release((void *)g_game_state_cache.lock, 0);
		if (g_game_state_cache.slot_valid[saved_slot])
		{
			saved_header = g_game_state_globals.saved_headers[g_game_state_globals.slot];
			if (game_state_header_fits_build(&saved_header))
			{
				/* mark both headers as local without disconnecting the game */
				((s_game_options *)saved_header.session_options)->simulation_mode = _simulation_local;
				((s_game_options *)g_game_state_globals.arena->session_options)->simulation_mode = _simulation_local;
				if (g_current_game && g_current_game->is_running &&
					session_options_match((s_game_options const *)&g_current_game->game_type,
						(s_game_options const *)saved_header.session_options) &&
					/* loaded_level_part, read this way to match the original's code */
					structure_change((short)*(long *)&saved_header.loaded_level_part, true) &&
					game_state_headers_match(&saved_header, g_game_state_globals.arena))
				{
					// Translate the revert request into the flags the sound callbacks read.
					bool keeps_cinematic_music = (revert_flags >> _revert_keep_cinematic_music_bit) & 1;
					dword callback_flags;
					if (revert_flags & k_revert_keep_sounds_flag)
						callback_flags = k_load_keep_sounds_flag;
					else
						callback_flags = 0;
					if (keeps_cinematic_music)
						callback_flags |= (dword)k_load_keep_cinematic_music_flag;
					else
						callback_flags &= ~k_load_keep_cinematic_music_flag;

#if GAME_BUILD /* A persistent header mismatch leaves the console in the retry loop below. */
					if (!game_state_read_last_save(&saved_header))
					{
						port_game_note("the last checkpoint cannot be read, so the game goes back to the main menu");
						main_menu_request(_menu_open_reason_none);
						return;
					}
					game_state_modules_call_before_load(callback_flags);
					memcpy(g_game_state_globals.base_address, g_state_read_back, k_game_state_size);
#else
					// Retry until the header in memory matches, regardless of the read result. It matches before
					// the read too, so a read that fails without touching it ends the loop.
					game_state_modules_call_before_load(callback_flags);
					for (;;)
					{
						game_state_cache_read(g_game_state_globals.slot);
						if (game_state_headers_match(&saved_header, g_game_state_globals.arena))
							break;
					}
#endif
					game_state_modules_call_after_load(callback_flags);
					return;
				}
			}
		}
	}
	main_globals.reset_map = true;
}

// Loads a saved game from a profile for local play and rebinds players to the current controllers and profiles.
// A compatible header resets the network session before the running game is checked.
// If the game fits, saves a checkpoint. On the console that happens even if the full read fails.
// @retail 0x1240b0
void game_state_load_from_profile(long profile_index)
{
	s_arena_header saved_header;
#if GAME_BUILD /* The port checks and loads one copy. The console rereads the file over the running game. */
	bool is_read = game_state_profile_read(profile_index, g_state_read_back, k_game_state_size);
	saved_header = *(s_arena_header const *)g_state_read_back;
	if (!is_read)
		port_game_note("the saved campaign cannot be read, so the level starts from its beginning");
	if (is_read && game_state_header_fits_build(&saved_header))
#else
	if (game_state_profile_read_header(profile_index, &saved_header, sizeof(saved_header), k_game_state_size) &&
		game_state_header_fits_build(&saved_header))
#endif
	{
		network_session_manager_reset();
		((s_game_options *)saved_header.session_options)->simulation_mode = _simulation_local;
		((s_game_options *)g_game_state_globals.arena->session_options)->simulation_mode = _simulation_local;
		if (g_current_game && g_current_game->is_running &&
			session_options_match((s_game_options const *)&g_current_game->game_type,
				(s_game_options const *)saved_header.session_options) &&
			structure_change(saved_header.loaded_level_part, true) &&
			game_state_headers_match(&saved_header, g_game_state_globals.arena))
		{
			game_state_modules_call_before_load(k_load_local_game_flags);
#if GAME_BUILD
			memcpy(g_game_state_globals.base_address, g_state_read_back, k_game_state_size);
#else
			game_state_profile_read(profile_index, g_game_state_globals.base_address, k_game_state_size);
#endif
			game_state_modules_call_after_load(k_load_local_game_flags);
			game_state_write_next_copy();
			g_game_state_globals.was_loaded_from_profile = true;
		}
	}
}

// Restores the game state from a core file, starting its game if necessary. A compatible header resets
// the network session. Only the startup path requests the main menu if startup, the BSP change or the
// header comparison fails. If the full read fails, the port requests the main menu and skips the load
// callbacks. The console runs the callbacks even if the full read fails.
// @retail 0x124380
void game_state_restore_from_core_file(char const *name)
{
	s_arena_header core_header;
	bool needed_map_change = false;
	if (game_state_core_read(name, &core_header, sizeof(core_header)) && game_state_header_fits_build(&core_header))
	{
		network_session_manager_reset();
		((s_game_options *)core_header.session_options)->simulation_mode = _simulation_local;
		((s_game_options *)g_game_state_globals.arena->session_options)->simulation_mode = _simulation_local;
		if (!g_current_game || !g_current_game->is_running ||
			!session_options_match((s_game_options const *)&g_current_game->game_type,
				(s_game_options const *)core_header.session_options))
		{
			needed_map_change = true;
			if (!main_change_map((s_game_options const *)core_header.session_options))
			{
				main_menu_request(_menu_open_reason_none);
				return;
			}
		}
		if (structure_change(core_header.loaded_level_part, true) &&
			game_state_headers_match(&core_header, g_game_state_globals.arena))
		{
#if GAME_BUILD /* A short read on the console can leave part of the old game state in place. */
			if (!game_state_core_read(name, g_state_read_back, k_game_state_size))
			{
				port_game_note("a core file ends early, so the game goes back to the main menu");
				main_menu_request(_menu_open_reason_none);
				return;
			}
			game_state_modules_call_before_load(k_load_local_game_flags);
			memcpy(g_game_state_globals.base_address, g_state_read_back, k_game_state_size);
#else
			game_state_modules_call_before_load(k_load_local_game_flags);
			game_state_core_read(name, g_game_state_globals.base_address, k_game_state_size);
#endif
			game_state_modules_call_after_load(k_load_local_game_flags);
			return;
		}
		if (needed_map_change)
			main_menu_request(_menu_open_reason_none);
	}
}

long player_slot_get_single_signed_in_slot(void);
long player_slot_get_single_profile_index(void);

// Saves the game state to the player's profile after trying to restore the selected checkpoint.
// Runs only in a solo campaign. Saves even if the restore requests a map restart.
// The background write uses a copy in borrowed texture memory.
// Without that memory the call waits for the write and updates task only on success.
// @retail 0x1241b0
void game_state_save_to_profile(s_saved_game_file_task_view *task)
{
	if (g_current_game->game_type != _game_state_campaign || g_current_game->is_cooperative_byte)
		return;
	long slot_index = player_slot_get_single_signed_in_slot();
	long profile_index = player_slot_get_single_profile_index();
	game_state_restore_selected_save(k_revert_without_sounds);

	// A background write needs its own copy because play can resume before it finishes.
	long state_copy = texture_cache_borrow_with_timeout(k_game_state_size, 0, 0, (long)game_state_cache_block_release,
		k_texture_cache_borrow_maximum_updates, k_texture_cache_borrow_timeout_seconds);
	if (state_copy)
	{
		memcpy((void *)state_copy, g_game_state_globals.base_address, k_game_state_size);
		void const *body = buffer_after_header((void *)state_copy, (long)sizeof(s_arena_header));
		if (saved_game_auxiliary_write_begin(profile_index, (void *)state_copy, (long)sizeof(s_arena_header), body,
			k_game_state_size - (long)sizeof(s_arena_header), task))
			player_slot_mark_campaign_saved(slot_index);
	}
	else if (game_state_profile_write(profile_index, g_game_state_globals.base_address,
		(long)sizeof(s_arena_header), k_game_state_size))
	{
		task->error = _saved_game_error_none;
		task->done = true;
		task->succeeded = true;
		player_slot_mark_campaign_saved(slot_index);
	}
}

s_vertical_blank_counts g_vertical_blank_counts;
