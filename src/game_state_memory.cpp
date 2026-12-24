// @flags /O2 /arch:SSE /Gr
/* GAME_STATE_MEMORY.CPP: the game state allocator

Retail inlines game_state_reserve_block into callers optimized for speed and calls
it from callers optimized for size.

- The size is checksummed from a local copy. Taking the parameter's address
  keeps it on the stack, where retail passes it in eax.
- game_state_malloc_aligned is one instruction short of a match: retail
  computes the aligned pointer as lea eax, [ebx + ecx], this source as
  lea eax, [ecx + ebx]. */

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

// Takes a block from the game state memory and adds its size to the checksum of the layout.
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

/* a loop allocator whose header and pool are in the game state */
__declspec(noinline) s_loop_allocator *game_state_loop_allocator_new(long size, char const *name);
// @retail 0x123dd0
s_loop_allocator *game_state_loop_allocator_new(long size, char const *name)
{
	s_loop_allocator *loop = (s_loop_allocator *)game_state_reserve_block(name, "loop allocator", size + 0x50);

	loop_allocator_initialize(loop, size, name, NULL);
	return loop;
}

/* the allocator of the data arrays kept in the game state (defined in game_state_memory.h) */

// @retail 0x124700
void *c_game_state_allocator::allocate(long size)
{
	long aligned_size = (size + 3) & ~3;
	void *result = game_state_globals.base_address + game_state_globals.cpu_allocation_size;

	game_state_globals.cpu_allocation_size += aligned_size;
	crc32_add_bytes(&game_state_globals.allocation_size_checksum, &aligned_size, sizeof(aligned_size));

	return result;
}

/* the game state's memory and its copy on the utility drive (game_state_cache.cpp) */
void *game_state_cache_allocate(long cpu_size, long gpu_size);
void game_state_cache_files_open(void);
void game_state_cache_files_close(void);
void game_state_cache_write(short slot);
extern bool g_game_state_cache_allocated;

/* the time of the last save (copied to the network connection timers) */
extern s_connection_counter g_main_time_last_frame_vblank_count;

// Allocates and clears the game state memory, opens its files and makes its header and allocator.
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

// Closes the files of the game state and clears its globals.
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

/* saves the game state: its header to the next of the two saved copies, its
   memory to the cache file of that slot */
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

/* the texture cache's lent blocks (texture_cache_bitmaps.cpp) */
void texture_cache_take_back_block(long address);
extern long g_saved_game_request_count;

/* gives back the texture cache block holding a copy of the game state,
   unless (g_saved_game_request_count) something still needs it */
// @retail 0x124190
void __stdcall game_state_cache_block_release(void *address, long user_data)
{
	if (g_saved_game_request_count <= 0)
	{
		texture_cache_take_back_block((long)address);
	}
}

/* ---- the game state's core files (d:\core\<name>.bin) ---- */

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

static inline void file_ref_set_name(s_file_path_record *reference, char const *name)
{
	if (reference->flags & 1)
	{
		file_path_string_cut_last_part(reference->path);
	}
	file_path_append_name(reference->path, name);
	reference->flags |= 1;
}

/* the file of a core: a full path as it is, a name in d:\core */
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

/* whether a core's header belongs to this build and this game state */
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
void __stdcall game_state_cache_lock_release(void *arg_0, long arg_1);
bool game_state_cache_read(short arg_0);
bool __stdcall structure_change(short arg_0, bool arg_1);
void game_state_modules_call_before_load(dword arg_0);
void game_state_modules_call_after_load(dword arg_0);

// Restores the last saved game state, or asks for the map to be reset when that fails.
// @retail 0x123f60
void game_state_restore_last_save(dword arg_0)
{
	s_arena_header local_0;
	if (game_state_globals.has_valid_save)
	{
		short local_1 = game_state_globals.slot;
		if (g_game_state_cache.lock)
			game_state_cache_lock_release((void *)g_game_state_cache.lock, 0);
		if (g_game_state_cache.slot_valid[local_1])
		{
			local_0 = game_state_globals.saved_headers[game_state_globals.slot];
			if (game_state_header_fits_build(&local_0))
			{
				*((byte *)local_0.session_options + 4) = true;
				*((byte *)game_state_globals.arena->session_options + 4) = true;
				if (g_current_game_options && g_current_game_options->is_running &&
					session_options_match((s_session_options const *)((byte *)g_current_game_options + 8), (s_session_options const *)local_0.session_options) &&
					structure_change((short)*(long *)((byte *)&local_0 + 0x1248), true) &&
					game_state_headers_match(&local_0, game_state_globals.arena))
				{
					bool local_3 = (arg_0 >> 1) & 1;
					dword local_2;
					if (arg_0 & 1) local_2 = 0x20;
					else local_2 = 0;
					if (local_3) local_2 |= 0x40;
					else local_2 &= ~0x40;
					game_state_modules_call_before_load(local_2);
					for (;;)
					{
						game_state_cache_read(game_state_globals.slot);
						if (game_state_headers_match(&local_0, game_state_globals.arena))
							break;
					}
					game_state_modules_call_after_load(local_2);
					return;
				}
			}
		}
	}
	main_globals.reset_map = true;
}

void network_session_manager_reset(void);
bool game_state_profile_read_header(long arg_0, void *arg_1, long arg_2, long arg_3);
void game_state_profile_read(long arg_0, void *arg_1, long arg_2);

// Loads the campaign saved in a profile if it fits the running game, then saves it as a new copy.
// @retail 0x1240b0
void game_state_load_from_profile(long arg_0)
{
	s_arena_header local_0;
	if (game_state_profile_read_header(arg_0, &local_0, sizeof(local_0), 0x3fe000) && game_state_header_fits_build(&local_0))
	{
		network_session_manager_reset();
		*((byte *)local_0.session_options + 4) = true;
		*((byte *)game_state_globals.arena->session_options + 4) = true;
		if (g_current_game_options && g_current_game_options->is_running &&
			session_options_match((s_session_options const *)((byte *)g_current_game_options + 8), (s_session_options const *)local_0.session_options) &&
			structure_change((short)*(long *)((byte *)&local_0 + 0x1248), true) &&
			game_state_headers_match(&local_0, game_state_globals.arena))
		{
			game_state_modules_call_before_load(0xc);
			game_state_profile_read(arg_0, game_state_globals.base_address, 0x3fe000);
			game_state_modules_call_after_load(0xc);
			game_state_write_next_copy();
			game_state_globals.was_loaded_from_profile = true;
		}
	}
}

bool __stdcall main_change_map(s_session_options const *arg_0);
void __stdcall main_menu_request(long arg_0);

// Loads the game state from a core file, starting the game it belongs to first when needed.
// @retail 0x124380
void game_state_restore_from_core_file(char const *arg_0)
{
	s_arena_header local_0;
	bool local_1 = false;
	if (game_state_core_read(arg_0, &local_0, sizeof(local_0)) && game_state_header_fits_build(&local_0))
	{
		network_session_manager_reset();
		*((byte *)local_0.session_options + 4) = true;
		*((byte *)game_state_globals.arena->session_options + 4) = true;
		if (!g_current_game_options || !g_current_game_options->is_running ||
			!session_options_match((s_session_options const *)((byte *)g_current_game_options + 8), (s_session_options const *)local_0.session_options))
		{
			local_1 = true;
			if (!main_change_map((s_session_options const *)local_0.session_options))
			{
				main_menu_request(0);
				return;
			}
		}
		if (structure_change((short)*(long *)((byte *)&local_0 + 0x1248), true) &&
			game_state_headers_match(&local_0, game_state_globals.arena))
		{
			game_state_modules_call_before_load(0xc);
			game_state_core_read(arg_0, game_state_globals.base_address, 0x3fe000);
			game_state_modules_call_after_load(0xc);
			return;
		}
		if (local_1)
			main_menu_request(0);
	}
}

#include "physical_memory.h"
#include "settings_and_options_screens.h"
#include <xtl.h>
long player_slot_get_single_profile(void);
long player_slot_get_single_profile_index(void);
void player_slot_mark_campaign_saved(long arg_0);
bool __stdcall saved_game_auxiliary_write_begin(long arg_0, void const *arg_1, long arg_2, void const *arg_3, long arg_4, s_saved_game_read *arg_5);
bool game_state_profile_write(long arg_0, void const *arg_1, long arg_2, long arg_3);

// Goes back to the last save and writes that game state to the profile of the single player.
// @retail 0x1241b0
void game_state_save_to_profile(s_saved_game_read *arg_0)
{
	if (*(long *)((byte *)g_current_game_options + 8) != 1 || *((byte *)g_current_game_options + 0x134))
		return;
	long local_0 = player_slot_get_single_profile();
	long local_1 = player_slot_get_single_profile_index();
	game_state_restore_last_save(0);
	long local_2 = texture_cache_borrow_with_timeout(0x3fe000, 0, 0, (long)game_state_cache_block_release, 90, 1.0f);
	if (local_2)
	{
		memcpy((void *)local_2, game_state_globals.base_address, 0x3fe000);
		void const *local_3 = buffer_after_header((void *)local_2, 0x1288);
		if (saved_game_auxiliary_write_begin(local_1, (void *)local_2, 0x1288, local_3, 0x3fcd78, arg_0))
			player_slot_mark_campaign_saved(local_0);
	}
	else if (game_state_profile_write(local_1, game_state_globals.base_address, 0x1288, 0x3fe000))
	{
		arg_0->error = 0;
		arg_0->done = true;
		arg_0->success = true;
		player_slot_mark_campaign_saved(local_0);
	}
}

s_counters_storage g_counters_storage;
