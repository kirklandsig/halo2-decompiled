// @flags /O2 /arch:SSE /Gr
/* The memory of the game state: one block of 0x3fe000 bytes with everything that a checkpoint has to bring
   back. The parts of the game take their pieces of it at startup. It is saved here as a checkpoint or to a
   profile, and loaded again from the last checkpoint, a profile or a core file. */

#include "base_definitions.h"
#include "counters_storage.h"
#include "game_state_memory.h"
#include "game_state_cache.h"
#include "crc.h"
#include "data_array.h"
#include "loop_allocator.h"
#include "globals.h"
#include "link_connection.h"
#include "network_session_records.h"
#include "files.h"
#include "texture_cache_allocation_retry.h"
#include <new>
#include <string.h>

void loop_allocator_initialize(s_loop_allocator *loop, long size, const char *name, c_memory_source *source);

s_allocator_storage g_allocator_storage;

// Takes a block from the game state, its size rounded up to 4 bytes. The sizes go into a checksum, and a
// saved state is only loaded when its checksum is the same, so that every block is in the same place. The
// name and the type are not used, and a block is never given back.
// @retail 0x123d40
void *game_state_reserve_block(
	char const *name,
	char const *type,
	long size)
{
	long aligned_size = (size + 3) & ~3;
	void *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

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

__declspec(noinline) s_loop_allocator *game_state_loop_allocator_new(long size, char const *name);

// Makes a loop allocator in the game state: a header of 0x50 bytes, then the memory that it hands out.
// @retail 0x123dd0
s_loop_allocator *game_state_loop_allocator_new(long size, char const *name)
{
	s_loop_allocator *loop = (s_loop_allocator *)game_state_reserve_block(name, "loop allocator", size + 0x50);

	loop_allocator_initialize(loop, size, name, NULL);
	return loop;
}

// Does the same as game_state_reserve_block, for the data arrays that are kept in the game state.
// @retail 0x124700
void *c_game_state_allocator::allocate(long size)
{
	long aligned_size = (size + 3) & ~3;
	void *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

	return result;
}

/* the memory itself and its two copies on the disk (game_state_cache.cpp) */
void *game_state_cache_allocate(long cpu_size, long gpu_size);
void game_state_cache_files_open(void);
void game_state_cache_files_close(void);
void game_state_cache_write(short slot);
extern bool g_game_state_cache_allocated;

/* the count of vertical blanks at the last frame, from which the length of the next frame is measured */
extern s_connection_counter g_main_time_last_frame_vblank_count;

// Allocates and clears the game state: 0x3be000 bytes for the processor, then 0x40000 for the graphics
// device. Opens the files of its two copies and takes the first two blocks, its header and its allocator.
// @retail 0x123b30
void game_state_allocate_storage(void)
{
	if (!game_state_globals.initialized)
	{
		game_state_globals.allocation_size_checksum = NONE;
		game_state_globals.base_address = (byte *)game_state_cache_allocate(0x3be000, 0x40000);
		memset(game_state_globals.base_address, 0, 0x3be000 + 0x40000);
		game_state_cache_files_open();
		game_state_globals.arena = (s_arena_header *)game_state_reserve_block("game state header", "header", sizeof(s_arena_header));
		game_state_globals.initialized = true;
		g_game_state_allocator = (c_data_allocator *)game_state_reserve_block("game state allocator", "allocator", sizeof(c_game_state_allocator));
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
	if (game_state_globals.initialized)
	{
		g_game_state_cache_allocated = false;
		game_state_cache_files_close();
		memset(&game_state_globals, 0, sizeof(game_state_globals));
	}
}

// Writes to the other slot so the current checkpoint remains available. Each header stays in memory.
// The first four callbacks prepare the save and the fifth restores physics. Resetting the frame clock
// excludes the time spent here from the next frame.
// @retail 0x123e20
void game_state_write_next_copy(void)
{
	for (short i = 0; i < 4; i++)
	{
		g_game_state_module_callback_table[i](0);
	}
	game_state_globals.counter = 0;
	game_state_globals.time = g_game_time_globals->game_time;
	game_state_globals.has_previous_save = game_state_globals.has_valid_save;
	game_state_globals.slot = (game_state_globals.slot + 1) % 2;
	game_state_cache_write(game_state_globals.slot);
	game_state_globals.has_valid_save = true;
	memcpy(&game_state_globals.saved_headers[game_state_globals.slot], game_state_globals.arena, sizeof(s_arena_header));
	g_game_state_module_callback_table[4](0);
	g_main_time_last_frame_vblank_count = g_counters_storage.current;
}

/* takes back memory that the texture cache has lent (texture_cache_bitmaps.cpp) */
void texture_cache_take_back_block(long address);
extern long g_saved_game_request_count;

// The texture cache calls this when it wants the block back that game_state_save_to_profile borrowed. The
// block stays as long as any saved game request is unfinished, as the write may still read from it.
// @retail 0x124190
void __stdcall game_state_cache_block_release(void *address, long user_data)
{
	if (g_saved_game_request_count <= 0)
	{
		texture_cache_take_back_block((long)address);
	}
}

/* A core file is a whole game state in a file of its own, d:\core\<name>.bin. */

char *csprintf_1024(char *buffer, const char *format, ...);
bool __stdcall version_is_compatible(char const *version);
bool __stdcall session_options_are_valid(s_session_options const *options);
bool __stdcall session_options_match(s_session_options const *a, s_session_options const *b);

static inline void file_ref_clear(s_file_path_record *reference)
{
	memset(reference, 0, sizeof(*reference));
	reference->signature = 'filo';
	reference->location = NONE;
}

/* Puts a file name at the end of the path, in place of the one it has if bit 0 of the flags is set. */
static inline void file_ref_set_name(s_file_path_record *reference, char const *name)
{
	if (reference->flags & 1)
	{
		file_path_string_cut_last_part(reference->path);
	}
	file_path_append_name(reference->path, name);
	reference->flags |= 1;
}

// Appends .bin to the name. Only a drive letter followed by a colon and a backslash bypasses d:\core.
// @retail 0x124490
void game_state_core_get_file(char const *name, s_file_path_record *reference)
{
	char path[1024];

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
		header->checksum == (long)game_state_globals.allocation_size_checksum &&
		header->base_address == (long)game_state_globals.base_address)
	{
		long length = strlen(header->map_name);

		if (length && strchr(header->map_name, '\\') && session_options_are_valid((s_session_options const *)header->session_options))
		{
			result = true;
		}
	}
	return result;
}

// Checks the build only for header. Both headers must agree on the map name and identifier, the structure
// BSP and the session settings compared by session_options_match.
// @retail 0x124590
bool game_state_headers_match(s_arena_header const *header, s_arena_header const *other)
{
	bool result = false;

	if (game_state_header_fits_build(header) &&
		!strcmp(other->map_name, header->map_name) &&
		other->map_identifier == header->map_identifier &&
		session_options_match((s_session_options const *)other->session_options, (s_session_options const *)header->session_options) &&
		other->loaded_level_part == header->loaded_level_part)
	{
		result = true;
	}
	return result;
}

// Reads the first size bytes of a core file. False if the file cannot be opened or read.
// @retail 0x124640
bool game_state_core_read(char const *name, void *buffer, dword size)
{
	s_file_path_record reference;
	dword error;
	bool result = false;

	game_state_core_get_file(name, &reference);
	if (file_ref_open(&reference, 1, &error))
	{
		result = file_ref_read(&reference, size, buffer, false);
		file_ref_close(&reference);
	}
	return result;
}

#include "main_globals.h"
void __stdcall game_state_cache_lock_release(void *address, long user_data);
bool game_state_cache_read(short slot);
bool __stdcall structure_change(short bsp_index, bool unload_previous);
void game_state_modules_call_before_load(dword flags);
void game_state_modules_call_after_load(dword flags);

// Goes back to the last checkpoint, or asks for the level to start again when there is none that fits the
// running game. Bit 0 of revert_flags keeps selected sounds (callback flag 0x20). Bit 1 adds cinematic
// music (0x40). Keeping class 0x26 playback requires both bits.
// @retail 0x123f60
void game_state_restore_last_save(dword revert_flags)
{
	s_arena_header saved_header;
	if (game_state_globals.has_valid_save)
	{
		short saved_slot = game_state_globals.slot;
		if (g_game_state_cache.lock)
			game_state_cache_lock_release((void *)g_game_state_cache.lock, 0);
		if (g_game_state_cache.slot_valid[saved_slot])
		{
			saved_header = game_state_globals.saved_headers[game_state_globals.slot];
			if (game_state_header_fits_build(&saved_header))
			{
				/* the simulation mode of both headers: 1 is a game without the network */
				*((byte *)saved_header.session_options + 4) = true;
				*((byte *)game_state_globals.arena->session_options + 4) = true;
				if (g_current_game_options && g_current_game_options->is_running &&
					session_options_match((s_session_options const *)((byte *)g_current_game_options + 8), (s_session_options const *)saved_header.session_options) &&
					/* loaded_level_part, read this way to match the original's code */
					structure_change((short)*(long *)((byte *)&saved_header + 0x1248), true) &&
					game_state_headers_match(&saved_header, game_state_globals.arena))
				{
					bool keeps_cinematic_music = (revert_flags >> 1) & 1;
					dword callback_flags;
					if (revert_flags & 1) callback_flags = 0x20;
					else callback_flags = 0;
					if (keeps_cinematic_music) callback_flags |= 0x40;
					else callback_flags &= ~0x40;
					game_state_modules_call_before_load(callback_flags);
					/* Only the header comparison ends the loop. The read result is ignored. */
					for (;;)
					{
						game_state_cache_read(game_state_globals.slot);
						if (game_state_headers_match(&saved_header, game_state_globals.arena))
							break;
					}
					game_state_modules_call_after_load(callback_flags);
					return;
				}
			}
		}
	}
	main_globals.reset_map = true;
}

void network_session_manager_reset(void);
bool game_state_profile_read_header(long profile_index, void *header, long header_size, long total_size);
void game_state_profile_read(long profile_index, void *state, long size);

// If the profile header fits the running game, reads the state and saves a checkpoint even if the full
// read fails. Flags 0xc switch to local play and rebind players to the current controllers and profiles.
// @retail 0x1240b0
void game_state_load_from_profile(long profile_index)
{
	s_arena_header saved_header;
	if (game_state_profile_read_header(profile_index, &saved_header, sizeof(saved_header), 0x3fe000) && game_state_header_fits_build(&saved_header))
	{
		network_session_manager_reset();
		*((byte *)saved_header.session_options + 4) = true;
		*((byte *)game_state_globals.arena->session_options + 4) = true;
		if (g_current_game_options && g_current_game_options->is_running &&
			session_options_match((s_session_options const *)((byte *)g_current_game_options + 8), (s_session_options const *)saved_header.session_options) &&
			structure_change((short)*(long *)((byte *)&saved_header + 0x1248), true) &&
			game_state_headers_match(&saved_header, game_state_globals.arena))
		{
			game_state_modules_call_before_load(0xc);
			game_state_profile_read(profile_index, game_state_globals.base_address, 0x3fe000);
			game_state_modules_call_after_load(0xc);
			game_state_write_next_copy();
			game_state_globals.was_loaded_from_profile = true;
		}
	}
}

bool __stdcall main_change_map(s_session_options const *requested_options);
void __stdcall main_menu_request(long reason);

// Starts the core's game if necessary. Only that path requests the main menu if startup, the BSP change
// or the header comparison fails. Once the headers match, the load callbacks run even if the full read fails.
// @retail 0x124380
void game_state_restore_from_core_file(char const *name)
{
	s_arena_header core_header;
	bool game_was_started = false;
	if (game_state_core_read(name, &core_header, sizeof(core_header)) && game_state_header_fits_build(&core_header))
	{
		network_session_manager_reset();
		*((byte *)core_header.session_options + 4) = true;
		*((byte *)game_state_globals.arena->session_options + 4) = true;
		if (!g_current_game_options || !g_current_game_options->is_running ||
			!session_options_match((s_session_options const *)((byte *)g_current_game_options + 8), (s_session_options const *)core_header.session_options))
		{
			game_was_started = true;
			if (!main_change_map((s_session_options const *)core_header.session_options))
			{
				main_menu_request(0);
				return;
			}
		}
		if (structure_change((short)*(long *)((byte *)&core_header + 0x1248), true) &&
			game_state_headers_match(&core_header, game_state_globals.arena))
		{
			game_state_modules_call_before_load(0xc);
			game_state_core_read(name, game_state_globals.base_address, 0x3fe000);
			game_state_modules_call_after_load(0xc);
			return;
		}
		if (game_was_started)
			main_menu_request(0);
	}
}

#include "physical_memory.h"
#include "settings_and_options_screens.h"
#include <xtl.h>
long player_slot_get_single_profile(void);
long player_slot_get_single_profile_index(void);
void player_slot_mark_campaign_saved(long index);
bool __stdcall saved_game_auxiliary_write_begin(long file_index, void const *header, long header_size, void const *body, long body_size, s_saved_game_read *task);
bool game_state_profile_write(long profile_index, void const *state, long header_size, long total_size);

// In a solo campaign, tries to restore the checkpoint and saves the resulting state to the player's profile
// even if the restore requests a map restart. The background write uses a copy in borrowed texture memory.
// Without that memory the call waits for the write and updates task only on success.
// @retail 0x1241b0
void game_state_save_to_profile(s_saved_game_read *task)
{
	if (*(long *)((byte *)g_current_game_options + 8) != 1 || *((byte *)g_current_game_options + 0x134))
		return;
	long slot_index = player_slot_get_single_profile();
	long profile_index = player_slot_get_single_profile_index();
	game_state_restore_last_save(0);
	long state_copy = texture_cache_borrow_with_timeout(0x3fe000, 0, 0, (long)game_state_cache_block_release, 90, 1.0f);
	if (state_copy)
	{
		memcpy((void *)state_copy, game_state_globals.base_address, 0x3fe000);
		void const *body = buffer_after_header((void *)state_copy, 0x1288);
		if (saved_game_auxiliary_write_begin(profile_index, (void *)state_copy, 0x1288, body, 0x3fcd78, task))
			player_slot_mark_campaign_saved(slot_index);
	}
	else if (game_state_profile_write(profile_index, game_state_globals.base_address, 0x1288, 0x3fe000))
	{
		task->error = 0;
		task->done = true;
		task->success = true;
		player_slot_mark_campaign_saved(slot_index);
	}
}

s_counters_storage g_counters_storage;
