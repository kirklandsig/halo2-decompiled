// @flags /O2 /Gr
// The callbacks that prepare each subsystem for a save or load and restore its connections to the game state.
// Start at g_game_state_module_callback_table for the order in which they run.
// decal_vertex_cache_initialize, at the end, makes the vertex buffer and cache for decals,
// marks that the renderer draws on surfaces.

#include "tag_groups.h"
#include "object_kinds.h"
#include "decal_vertex_block_owners.h"
#include "physlib_bsp_references.h"
#include "base_definitions.h"
#include <xtl.h>
#include <float.h>
#include <stddef.h>
#include <string.h>
#include <new>
#include "game_state_memory.h"
#include "checkpoint_sequence.h"
#include "globals.h"
#include "game_state_module_callbacks.h"
#include "object_iterator.h"
#include "object_datum.h"
#include "game_state_modules.h"
#include "game_loop.h"
#include "crc.h"
#include "physical_memory.h"
#include "looping_sounds.h"
#include "object_looping_sound_playback.h"
#include "sound_playback.h"
#include "party_and_match_sessions.h"
#include "simulation_map_dispose.h"
#include "simulation_world_and_updates.h"
#include "game_engine_authority_transfer.h"
#include "sound_effect_playback.h"
#include "camera_modes.h"
#include "structure_location.h"
#include "resource_requests.h"
#include "looping_sound_tag_lookup.h"
#include "sound_playback_lookup.h"
#include "looping_sound_tag_control.h"
#include "map_tags_and_load_progress.h"
#include "sound_driver_voices_and_fades.h"
#include "sound_looping_paths.h"
#include "physlib_object_teardown.h"
#include "sound_class_definitions.h"
#include "sound_permutation_timing.h"
#include "physlib_entity_insertion.h"
#include "physlib_constraint_entities.h"
#include "player_hints.h"
#include "game_engine_defaults.h"
#include "record_pool.h"
#include "record_pool_slot.h"
#include "decal_records.h"
#include "render_geometry.h"
#include "firing_position_scoring.h"
#include "hud_messages_after_load.h"

enum
{
	k_no_sound_rate_limit = 0xff,
	k_d3d_resource_type_mask = 0x70000,
	k_decal_unmasked_resource_type = 0x20000,
	k_decal_vertex_page_count = 0x500,
	k_decal_vertex_page_shift = 6,
	k_decal_vertex_block_count = NUMBEROF(g_decal_vertex_block_owners.handles),
	k_decal_vertex_cache_table_bytes = sizeof(s_page_cache_allocator) + sizeof(s_record_pool) +
		k_decal_vertex_block_count * sizeof(s_physical_block) +
		((k_decal_vertex_block_count + k_page_cache_bitmap_word_mask) >> k_page_cache_bitmap_word_shift) * sizeof(dword)
};

// The load callback uses this view to reset the clock and ambiences of s_sound_system_view in sound_playback.cpp.
// This view stores the last update tick as a signed long.
struct s_sound_system_clock_view
{
	byte channel_and_voice_state[0x78];
	byte initialized;
	byte settings_and_update_state[0x80 - 0x79];
	long last_update_ticks;
	long clock_milliseconds;
	byte listeners_environments_and_fades[0x1f8 - 0x88];
	long ambience_index;
	byte ambience_time[4];  // A real in s_sound_system_view.
	long previous_ambience_index;
};

CHECK_OFFSET(s_sound_system_clock_view, last_update_ticks, 0x80);
CHECK_OFFSET(s_sound_system_clock_view, ambience_index, 0x1f8);
CHECK_OFFSET(s_sound_system_clock_view, previous_ambience_index, 0x200);

byte g_simulation_halt_requested;
byte g_simulation_halted;
byte g_simulation_loading_game_state;
s_sound_system_clock_view *g_sound_system_globals;
s_record_pool *g_sound_sources;
s_looping_sound_globals *g_object_looping_sound_globals;

// Deletes the decal group named by the evicted vertex block's owner entry and clears the entry.
// It can try to delete the owner again if decal_create has already released it.
// @retail 0x43820
void __stdcall decal_vertex_cache_on_block_delete(long index)
{
	dword *entry = g_decal_vertex_block_owners.handles + (index & k_record_pool_index_mask);
	if (*entry != NONE)
	{
		decal_delete_group(*entry);
		*entry = NONE;
	}
}

// Returns nonzero if normal eviction must leave this vertex block alone. That is so when the first decal of the
// group that shares the block is protected or permanent. A flush can still evict the block.
// The owner must be valid. The cache takes this 0 or 1 result through a bool callback.
// @retail 0x43850
long __stdcall decal_vertex_cache_block_is_busy(long index)
{
	long head_decal_index = g_decal_vertex_block_owners.handles[index & k_record_pool_index_mask];
	// The owner is a handle into the pool of fixed-size decal records.
	s_decal_datum *decal = (s_decal_datum *)((byte *)g_decals->data +
		(head_decal_index & k_record_pool_index_mask) * (long)sizeof(s_decal_datum));
	word flags = decal->flags;
	return (flags & k_decal_is_cache_protected_flag) || (flags & k_decal_is_permanent_flag);
}

byte g_camera_observer_was_reset;
byte g_resource_loading_full_wait_requested;
byte g_main_time_vblank_sync_overridden;
s_record_pool *g_impacts;
s_record_pool *g_impact_arrays;
/* Counts saves and loads in progress even when all bodies stay in the world. The count starts at -1,
   becomes 0 during physics startup and returns to -1 during shutdown. */
long g_physlib_save_load_depth = NONE;
byte g_physlib_bsp_body_enabled = 1;
s_physlib_body_observer_list *g_physlib_bsp_rigid_body;
void *g_physlib_bsp_contact_listener;

#define SIMULATION_MODE (g_current_game->simulation_mode)
#define ELEMENT(array, type, datum) ((type *)((array)->data + sizeof(type) * ((datum) & k_record_pool_index_mask)))

void __stdcall physlib_before_save_or_load(dword flags);
void __stdcall simulation_before_save(dword flags);
void __stdcall local_cameras_store_clusters(dword flags);
void __stdcall player_hints_before_save(dword flags);
void __stdcall physlib_after_save_or_load(dword flags);
void __stdcall game_state_memory_make_writable(dword flags);
void __stdcall movie_stop_before_load(dword flags);
void __stdcall simulation_before_load(dword flags);
void __stdcall game_state_allocator_after_load(dword flags);
void __stdcall object_looping_sounds_after_load(dword flags);
void __stdcall local_cameras_after_load(dword flags);
void __stdcall players_rebind_after_load(dword flags);
void __stdcall simulation_after_load(dword flags);
void __stdcall decal_vertex_cache_after_load(dword flags);
void __stdcall object_render_states_after_load(dword flags);
void __stdcall game_state_time_after_load(dword flags);
void __stdcall camera_modes_after_load(dword flags);
void __stdcall firing_position_owners_after_load(dword flags);
void __stdcall decal_vertex_cache_restore_owners(dword flags);
void __stdcall resource_loading_wait_after_load(dword flags);
void __stdcall checkpoint_sequence_after_load(dword flags);

// All callbacks in the order in which they run, in four groups: before and after a save, before and after a load.
// game_state_write_next_copy runs the two save groups. game_state_modules_call_before_load and
// game_state_modules_call_after_load run the load groups. The first group starts at zero. The constants in
// game_state_modules.h and globals.h give the other three starting indices.
// The flags passed to every callback are in game_state_modules.h.
// Sending the state to a joining machine also runs the save callbacks.
game_module_proc g_game_state_module_callback_table[k_game_state_module_callback_count] =
{
	// Before a save
	physlib_before_save_or_load,
	simulation_before_save,
	local_cameras_store_clusters,
	player_hints_before_save,
	// After a save
	physlib_after_save_or_load,
	// Before a load
	physlib_before_save_or_load,
	game_state_memory_make_writable,
	object_looping_sounds_before_load,
	movie_stop_before_load,
	simulation_before_load,
	// After a load
	game_state_allocator_after_load,
	callback_ignore_argument,
	sounds_after_load,
	object_looping_sounds_after_load,
	local_cameras_after_load,
	players_rebind_after_load,
	simulation_after_load,
	decal_vertex_cache_after_load,
	object_render_states_after_load,
	callback_ignore_argument,
	callback_ignore_argument,
	callback_ignore_argument,
	game_state_time_after_load,
	camera_modes_after_load,
	hud_messages_after_load,
	physlib_after_save_or_load,
	firing_position_owners_after_load,
	decal_vertex_cache_restore_owners,
	resource_loading_wait_after_load,
	checkpoint_sequence_after_load,
};

// Makes every object forget its cached render state after a load.
// @retail 0x3d380
void __stdcall object_render_states_after_load(dword flags)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} iteration;

	// The iterator returns an opaque object. All object types share the lighting cache field.
	object_iterator_new(&iteration.iterator, k_object_iterator_all_types, 0);
	for (iteration.object = object_advance_walk(&iteration.iterator); iteration.object;
		iteration.object = object_advance_walk(&iteration.iterator))
		((s_object_common_datum *)iteration.object)->lighting_cache_index = NONE;
}

// Sets the callbacks of the decal vertex cache again, as the cache lies in the game state.
// @retail 0x43970
void __stdcall decal_vertex_cache_after_load(dword flags)
{
	g_decal_vertex_cache->delete_proc = decal_vertex_cache_on_block_delete;
	g_decal_vertex_cache->busy_proc = (physical_block_busy_proc)decal_vertex_cache_block_is_busy;
}

// Suppresses reports of individual player additions and removals to the simulation world
// until it rebuilds its player list.
// @retail 0x67fb0
void __stdcall simulation_before_load(dword flags)
{
	g_simulation_loading_game_state = 1;
}

// The load path tests the simulation mode as a signed byte.
struct s_game_options_mode_view
{
	byte bytes_before_simulation_mode[offsetof(s_current_game, simulation_mode)];
	signed long simulation_mode : 8;
};

// Restores the local machine and rebuilds player lists, first in the session tracker (the watcher), then in the
// simulation world. With k_load_local_machine_only, the game disconnects and resumes the existing world if both the
// world and loaded mode are local. Otherwise the flag switches to local mode and restarts the world unless the map is
// restarting.
// @retail 0x67fc0
void __stdcall simulation_after_load(dword flags)
{
	// The world pointer is opaque. c_simulation_world_state exposes its role and player list.
	if (flags & k_load_local_machine_only)
	{
		network_session_manager_reset();
		c_simulation_world_state *world;
		if (SIMULATION_MODE == _simulation_local &&
			(world = (c_simulation_world_state *)g_simulation_shared_game)->role == _world_local)
		{
			simulation_world_disconnect(world);
			g_simulation_halted = 0;
			g_simulation_halt_requested = 0;
		}
		else
		{
			simulation_leave_map();
			if (SIMULATION_MODE == _simulation_distributed_client)
			{
				// Take over the match before clearing the game's references to the old network entities.
				SIMULATION_MODE = _simulation_distributed_authority;
				void *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
				if (engine)
					game_engine_on_authority_change(engine);
			}
			// The range check reads the simulation mode as a signed bit field to match the original's code.
			s_game_options_mode_view *mode_options = (s_game_options_mode_view *)g_current_game;
			long simulation_mode = mode_options->simulation_mode;
			if (simulation_mode >= _simulation_distributed_client && simulation_mode <= _simulation_distributed_authority)
			{
				game_engine_clear_simulation_entities();
				objects_detach_simulation_entities();
				breakable_surface_forget_groups();
			}
			SIMULATION_MODE = _simulation_local;
			simulation_begin_map();
		}
	}
	// Rebuild the player list only once the watcher has seen the loaded state.
	((c_simulation_world_state *)g_simulation_shared_game)->clear_players();
	simulation_watcher_after_game_state_load(g_simulation_session_tracker, flags);
	simulation_world_rebuild_players(g_simulation_shared_game);
	g_simulation_loading_game_state = 0;
}

// Requests a notice in the next running tick update so synchronous clients run save callbacks
// on the same tick. Neither client mode requests a notice.
// @retail 0x68090
void __stdcall simulation_before_save(dword flags)
{
	if (g_simulation_initialized && !(flags & k_save_load_skip_objects_and_sync_flag))
	{
		// This view of the world also holds the pending save notice.
		long role = ((c_simulation_world_state *)g_simulation_shared_game)->role;
		if (role != _world_synchronous_client && role != _world_distributed_client)
			((c_simulation_world_state *)g_simulation_shared_game)->save_sync_pending = 1;
	}
}

/* Makes both parts of the game state readable and writable. Write combining lets the processor
   send several writes to video memory together. */
static __forceinline void game_state_memory_set_protection(byte *base_address)
{
	XPhysicalProtect(base_address, k_game_state_cpu_bytes, PAGE_READWRITE);
	XPhysicalProtect(base_address + k_game_state_cpu_bytes, k_game_state_video_bytes, PAGE_READWRITE | PAGE_WRITECOMBINE);
}

// Allows the load to overwrite the game state.
// @retail 0x123b00
void __stdcall game_state_memory_make_writable(dword flags)
{
	game_state_memory_set_protection(g_game_state_globals.base_address);
}

// Records the loaded tick for hs_game_is_at_loaded_tick and clears the game clock's pause flag.
// @retail 0x124620
void __stdcall game_state_time_after_load(dword flags)
{
	g_game_state_globals.last_loaded_tick = g_game_time_globals->game_time;
	g_game_time_globals->is_paused = 0;
}

// Rebuilds the game state allocator at the same address because loading overwrites the allocator itself.
// @retail 0x124750
void __stdcall game_state_allocator_after_load(dword flags)
{
	new (g_game_state_allocator) c_game_state_allocator;
}

// Always resets the sound clock. Stops playback unless k_load_keep_sounds_flag is set.
// That flag keeps music. Cinematic music also needs k_load_keep_cinematic_music_flag.
// Other sounds survive only if they loop and their class selects the split mix, which uses separate front and rear
// effect levels.
// @retail 0x1264c0
void __stdcall sounds_after_load(dword flags)
{
	bool keep_sounds = (flags >> _load_keep_sounds_bit) & 1;
	bool keep_cinematic_music = (flags >> _load_keep_cinematic_music_bit) & 1;

	if (!keep_sounds)
		sound_system_pause_or_resume(_sound_pause_request_forget);

	if (g_sound_system_globals->initialized)
	{
		long sound_index;

		// Drop transient effects and decide which playing sounds can continue.
		sound_effects_delete_all();
		sound_index = data_datum_index(g_sound_sources, record_pool_get_next_used_index(g_sound_sources, 0));
		while (sound_index != NONE)
		{
			s_sound_playback *playback = SOUND_PLAYBACK_GET(sound_index);
			bool remove = true;

			if (keep_sounds)
			{
				// For a sound tag (the sound's record in the map), the flags member of
				// s_tag_instance points to the sound definition.
				// Calling sound_definition_get here could change how the original compiler assigns registers.
				long sound_class =
					((s_sound_definition *)g_tag_instances[playback->definition_index & k_tag_index_mask].flags)->sound_class_index;
				bool music = (short)sound_class == _sound_class_music || (short)sound_class == _sound_class_cinematic_music;

				if (music)
				{
					if (sound_class == _sound_class_cinematic_music)
						remove = !keep_cinematic_music;
					else
						remove = false;
				}
				else if ((1 << playback->state) & k_sound_looping_state_mask)
				{
					if ((byte)sound_class_by_index(sound_class)->send_mode == _sound_class_send_split)
						remove = false;
				}
			}

			if (remove)
				sound_playback_stop(sound_index, _sound_stop_group_dropped);
			else
				SOUND_PLAYBACK_GET(sound_index)->start_time = NONE;

			sound_index = data_datum_index(g_sound_sources,
				record_pool_get_next_used_index(g_sound_sources, sound_index == NONE ? 0 : (sound_index & k_record_pool_index_mask) + 1));
		}

		// Without keep_sounds all channels stop. With it, the surviving sounds get an update. That call does
		// nothing unless the game is running and more than one tick has passed since the last sound update.
		if (!keep_sounds)
			sound_driver_stop_all_channels();
		else
			sound_system_update_while_waiting();
	}

	// Reset the clock, ambience indices and saved end times. Leave the ambience timers alone.
	dword ticks = GetTickCount();
	s_sound_system_clock_view *globals = g_sound_system_globals;
	globals->last_update_ticks = ticks;
	globals->ambience_index = NONE;
	globals->previous_ambience_index = NONE;
	globals->clock_milliseconds = 0;
	g_object_looping_sound_globals->latest_sound_end_time = 0;
	g_object_looping_sound_globals->ducking_end_time = 0;
	if (!keep_sounds)
		looping_sounds_delete_all();
}

// Matches loaded players to signed-in players when k_load_rebind_players_flag is set.
// Unmatched locals get free user and controller slots, even disconnected ones if necessary.
// The player_entries buffer holds this machine's s_session_player records.
// @retail 0x14b660
void __stdcall players_rebind_after_load(dword flags)
{
	struct
	{
		long machine_address_storage[2]; // One six-byte s_machine_address (Ethernet address) and two spare bytes.
		long player_count;
		byte player_entries[sizeof(g_current_game->players)];
	} locals;

	if (flags & k_load_rebind_players_flag)
	{
		player_slots_list_local_players(locals.player_entries, locals.machine_address_storage, &locals.player_count);
		players_rebind_to_controllers(locals.machine_address_storage, locals.player_entries);
	}
}

// Resets the camera mode of each local player after a load, then switches the scripted camera on or off as
// the loaded state says.
// @retail 0x155360
void __stdcall camera_modes_after_load(dword flags)
{
	camera_modes_reset();
	camera_scripting_set_enabled(*g_camera_scripting_enabled);
}

// Shuts down movie playback before a load, returns borrowed texture cache memory
// and restores normal frame timing.
// @retail 0x155f10
void __stdcall movie_stop_before_load(dword flags)
{
	if (g_movie_player_state.initialized)
	{
		if (g_movie_player_state.movie)
		{
			bink_close_decoder(g_movie_player_state.movie);
			g_movie_player_state.movie = 0;
		}
		bink_release_memory();
		if (g_movie_player_state.has_vblank_override)
		{
			g_movie_player_state.has_vblank_override = 0;
			g_main_time_vblank_sync_overridden = 0;
		}
	}
}

// Saves the loaded part of the level (the structure BSP) and each local camera's region (cluster) unless
// _save_keep_camera_clusters_bit is set. Unassigned users and cameras outside all clusters get NONE. In the same BSP, a
// spawned player without a unit can request resources near the saved cluster.
// @retail 0x16eff0
void __stdcall local_cameras_store_clusters(dword flags)
{
	if ((bool)((~(flags >> _save_keep_camera_clusters_bit)) & 1))
	{
		long local_user;

		g_camera_observer_saved_clusters[0] = g_scenario_loaded_structure;
		for (local_user = 0; local_user < k_local_player_limit; local_user++)
		{
			bool valid = false;

			g_camera_observer_saved_clusters[local_user + 1] = NONE;
			if (local_user != NONE)
				valid = g_local_player_assignments->players_by_user[local_user] != NONE;
			if (valid)
			{
				s_location location;

				location_find_for_position(&location, &g_camera_observer_cameras[local_user].view.position);
				g_camera_observer_saved_clusters[local_user + 1] = location.cluster_index;
			}
		}
	}
}

// Resets local cameras. The next update requests all resources for each camera's cluster
// and those potentially visible from it. If a cutscene is playing, that update clears the request
// without the search.
// @retail 0x16f090
void __stdcall local_cameras_after_load(dword flags)
{
	g_camera_observer_was_reset = 1;
	for (long local_user = 0; local_user < k_local_player_limit; local_user++)
		camera_observer_reset(&g_camera_observer_cameras[local_user]);
}

// Requests three frames of urgent loading for scaled textures and required geometry.
// During these frames a new urgent read can evict blocks that were in use a few frames ago. It keeps the usual
// priority in the read queue. On the last frame the game waits for the urgent reads.
// Network modes skip the request. Multiplayer ignores it even in a local game.
// @retail 0x16f0c0
void __stdcall resource_loading_wait_after_load(dword flags)
{
	long mode = g_current_game->simulation_mode;

	if (mode < k_first_network_simulation_mode || mode > k_last_network_simulation_mode)
		g_resource_loading_full_wait_requested = 1;
}

// Returns the first occupied slot at or after index, or NONE for a negative index or no match.
// Keeps the bitmap pointer and upper bound in locals to match the original's code.
static __forceinline long record_pool_next_used_index(s_record_pool *array, long index)
{
	if (index >= 0 && index < array->high_water_index)
	{
		long count = array->high_water_index;
		dword *bits = array->bitmap;

		do
		{
			if (bits[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
				return index;
			index++;
		} while (index < count);
	}
	return NONE;
}

// Returns the next occupied record or NULL at the end without moving the cursor on failure.
static __forceinline s_record_pool_slot *record_pool_iterator_next_used(s_record_pool_iterator *iterator)
{
	s_record_pool *array = iterator->data;
	long index = record_pool_next_used_index(array, iterator->index + 1);

	if (index == NONE)
		return NULL;

	s_record_pool_slot *datum = (s_record_pool_slot *)(array->data + array->size * index);

	iterator->index = index;
	// The salt distinguishes successive records in the same slot.
	iterator->datum_index = (datum->salt << k_record_pool_salt_shift) | index;
	return datum;
}

// Restores each decal group's first decal as the owner of its shared vertex block.
// The owner table lives outside the save. Entries without a matching group stay unchanged.
// @retail 0x17d190
void __stdcall decal_vertex_cache_restore_owners(dword flags)
{
	if (g_decals->valid)
	{
		s_record_pool_iterator iterator;

		iterator.data = g_decals;
		iterator.index = NONE;
		while (record_pool_iterator_next_used(&iterator))
		{
			s_decal_datum *decal = ELEMENT(g_decals, s_decal_datum, iterator.datum_index);

			if (decal->first_index == iterator.datum_index)
				g_decal_vertex_block_owners.handles[decal->vertex_block_index & k_record_pool_index_mask] = iterator.datum_index;
		}
	}
}

// Clear the active marker for each tag before the loaded loops take over.
// @retail 0x1889d0
void __stdcall object_looping_sounds_before_load(dword flags)
{
	s_record_pool *array = g_object_looping_sounds;
	long loop_index = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (loop_index != NONE)
	{
		s_looping_sound_datum *loop = ELEMENT(array, s_looping_sound_datum, loop_index);

		if (looping_sound_find_by_tag(loop->tag_index) == loop_index)
		{
			long tag_index = loop->tag_index;
			// The inlined release repeats the lookup before clearing the bit.
			long active_index = looping_sound_find_by_tag(tag_index);
			if (active_index != NONE)
			{
				s_looping_sound_datum *active_loop = ELEMENT(array, s_looping_sound_datum, active_index);
				if (active_loop->tag_index == tag_index)
					active_loop->is_active_for_tag = 0;
			}
		}

		loop_index = data_datum_index(array, data_find_index(array, loop_index == NONE ? 0 : (loop_index & k_record_pool_index_mask) + 1));
	}
}

// Restores volumes, effect tracks and the loop instance that scripts select by each sound tag. Discards all physics
// contact loops. Of the selected loops, discards those that play once or started detached during a cutscene.
// k_load_keep_cinematic_music_flag exempts selected loops with music or cinematic music tracks from both checks.
// @retail 0x188ac0
void __stdcall object_looping_sounds_after_load(dword flags)
{
	bool keep_cinematic_music = (flags >> _load_keep_cinematic_music_bit) & 1;
	long loop_index = data_datum_index(g_object_looping_sounds, record_pool_get_next_used_index(g_object_looping_sounds, 0));
	s_tag_iterator iterator;
	long tag_datum;
	s_looping_sound_globals *globals;

	// Impact loops are discarded. A surviving loop selected by its tag can return to script control.
	while (loop_index != NONE)
	{
		s_looping_sound_datum *loop = ELEMENT(g_object_looping_sounds, s_looping_sound_datum, loop_index);

		if (loop->type == _object_looping_sound_on_impact)
			record_pool_release(g_object_looping_sounds, loop_index);
		else
		{
			word loop_flags = loop->flags;
			if ((bool)((loop_flags >> (long)_object_looping_sound_active_for_tag_bit) & 1))
			{
				long tag_index = loop->tag_index;
				// When keeping cinematic music, either music class in any normal loop sound exempts the whole loop.
				if (!(looping_sound_has_music_track(tag_index) && keep_cinematic_music))
				{
					if ((bool)((loop_flags >> (long)_object_looping_sound_detached_in_cutscene_bit) & 1) ||
						(((s_looping_sound_tag const *)g_tag_instances[tag_index & k_tag_index_mask].bytes)->flags & _looping_sound_plays_once_flag))
						record_pool_release(g_object_looping_sounds, loop_index);
					else
						looping_sound_set_active_instance(tag_index, loop_index);
				}
			}
		}

		loop_index = data_datum_index(g_object_looping_sounds,
			data_find_index(g_object_looping_sounds, loop_index == NONE ? 0 : (loop_index & k_record_pool_index_mask) + 1));
	}

	// Only the rate limits referenced by loaded sound tags are reset.
	iterator.next_index = 0;
	iterator.unsigned_group_tag = _tag_code_sound;
	while ((tag_datum = cache_list_find_next(&iterator)) != NONE)
	{
		// As in sounds_after_load, the direct cast avoids an extra inline call.
		s_sound_definition *definition = (s_sound_definition *)g_tag_instances[tag_datum & k_tag_index_mask].flags;

		if ((byte)definition->rate_limit_index != k_no_sound_rate_limit)
		{
			// This is &g_sound_globals_definition->rate_limits[definition->rate_limit_index].
			// Byte arithmetic keeps the same address calculation for the null check and all three stores.
			s_sound_rate_limit *entry = (s_sound_rate_limit *)((byte *)g_sound_globals_definition->rate_limits +
				definition->rate_limit_index * (long)sizeof(s_sound_rate_limit));

			if (entry)
			{
				entry->active_stage_index = NONE;
				entry->previous_check_time = 0;
				entry->end_time = 0;
			}
		}
	}

	/* Restores the sound settings and effect tracks and clears the slots for sounds that play once.
	   The four gains and the filter frequency and gain that follow them form one s_sound_driver_volumes.
	   Filling the slots with 0xff sets each tag_index to NONE, which marks a free slot. */
	globals = g_object_looping_sound_globals;
	sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
	memset(globals->slots, 0xff, (long)sizeof(globals->slots));
	sound_effect_tracks_restore();

	// Unless a script opts out, refresh the environment for sounds kept across the revert
	// if the first assigned player's camera is active and in a cluster.
	// FLT_MAX lets ambient loops finish fading in one update.
	if ((flags & k_load_keep_sounds_flag) && !g_object_looping_sound_globals->skip_environment_refresh)
		sound_listener_update_environments(FLT_MAX);
	g_object_looping_sound_globals->skip_environment_refresh = 0;
}

// Takes physics out of the game before a save or load. physlib_after_save_or_load rebuilds it.
// Unless k_save_load_skip_objects_and_sync_flag is set, tries to detach the physics of all objects,
// discards impacts and disables component creation. Detaching makes up to three passes, and some components can remain.
// k_save_load_detach_bsp_flag independently removes the level body and releases its references.
// @retail 0x1c3540
void __stdcall physlib_before_save_or_load(dword flags)
{
	if (!(flags & k_save_load_skip_objects_and_sync_flag))
	{
		physlib_objects_detach_all();
		record_pool_release_all(g_impacts);
		record_pool_release_all(g_impact_arrays);
		g_physlib_components_enabled = false;
	}
	if (flags & k_save_load_detach_bsp_flag)
	{
		physlib_bsp_remove_body();
		physlib_bsp_release_references();
		g_physlib_bsp_body_enabled = 0;
	}
	g_physlib_save_load_depth++;
}

// Rebuilds physics from the current game state. Pass the same flags as for physlib_before_save_or_load.
// Discarded impacts stay discarded.
// @retail 0x1c3590
void __stdcall physlib_after_save_or_load(dword flags)
{
	g_physlib_save_load_depth--;
	if (flags & k_save_load_detach_bsp_flag)
	{
		g_physlib_bsp_body_enabled = 1;
		physlib_bsp_create_structure_shapes();
		physlib_world_add_entity(g_physlib_bsp_rigid_body, 0);
		// The level body stores listener addresses as longs.
		g_physlib_bsp_rigid_body->physlib_body_add_contact_listener((long)g_physlib_bsp_contact_listener);
	}
	if (!(flags & k_save_load_skip_objects_and_sync_flag))
	{
		g_physlib_components_enabled = true;
		physlib_objects_rebuild();
	}
}

// Sets the callbacks of the table of firing position owners again, as the table lies in the game state.
// @retail 0x1c7f80
void __stdcall firing_position_owners_after_load(dword flags)
{
	g_firing_position_owners->hash_proc = firing_position_hash_owner_key;
	g_firing_position_owners->compare_proc = firing_position_is_same_key;
}

// Copies changed hints to signed-in local profiles with matching file indices.
// During play the disk write waits until later.
// @retail 0x1e6af0
void __stdcall player_hints_before_save(dword flags)
{
	player_hint_state_save_profiles(0);
}

// Cancels a queued checkpoint unless k_load_keep_pending_checkpoint_flag is set.
// Save requests already with the main loop stand.
// @retail 0x226030
void __stdcall checkpoint_sequence_after_load(dword flags)
{
	if (!(flags & k_load_keep_pending_checkpoint_flag))
		g_checkpoint_sequence_globals.stage = _checkpoint_stage_idle;
}

// Maps each vertex block to the first decal of the group that shares it. Loading updates only the slots of
// groups in the loaded state. The other slots stay unchanged.
s_decal_vertex_block_owners g_decal_vertex_block_owners;

extern D3DResource *g_decal_vertex_buffer;

// Makes the vertex buffer of the decals, whose 0x14000 bytes come from the end of the game state, and the
// cache that hands them out: 0x500 pages of 64 bytes, in at most 1024 blocks.
// @retail 0x43890
void decal_vertex_cache_initialize()
{
	// The header is accessed by byte offset to preserve both writes to Data and match the original's code.
	byte *resource = (byte *)VirtualAlloc(0, (long)sizeof(D3DResource), MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!resource)
		GetLastError();
	*(long *)(resource + (long)offsetof(D3DResource, Common)) = k_vertex_buffer_one_reference;
	g_decal_vertex_buffer = (D3DResource *)resource;

	// The save layout checksum includes the number of bytes reserved at the video end.
	long size = k_decal_vertex_page_count << k_decal_vertex_page_shift;
	g_game_state_globals.video_bytes_allocated += size;
	byte *buffer = (byte *)g_game_state_globals.base_address + k_game_state_size - g_game_state_globals.video_bytes_allocated;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, (long)sizeof(size));
	*(byte **)(resource + (long)offsetof(D3DResource, Data)) = buffer;
	*(long *)(resource + (long)offsetof(D3DResource, Lock)) = 0;

	// As in the original, Common is 1 here, so the address is always masked.
	if ((*(long *)(resource + (long)offsetof(D3DResource, Common)) & k_d3d_resource_type_mask) != k_decal_unmasked_resource_type)
		buffer = (byte *)((dword)buffer & k_vertex_buffer_physical_address_mask);
	c_data_allocator *allocator = g_game_state_allocator;
	*(byte **)(resource + (long)offsetof(D3DResource, Data)) = buffer;

	// The decal cache view exposes the callbacks of the page allocator at the same address.
	// The allocator lives in the save. The separate handles table maps each block to its group's first decal.
	// Filling the table with 0xff sets every handle to NONE because no block has an owner yet.
	void *table = g_game_state_allocator->allocate(k_decal_vertex_cache_table_bytes);
	physical_memory_allocator_setup((s_page_cache_allocator *)table, "decal vertex cache", k_decal_vertex_page_count,
		k_decal_vertex_page_shift, k_decal_vertex_block_count, decal_vertex_cache_on_block_delete,
		(physical_block_busy_proc)decal_vertex_cache_block_is_busy, 0, allocator);
	memset(g_decal_vertex_block_owners.handles, 0xff, sizeof(g_decal_vertex_block_owners.handles));
	g_decal_vertex_cache = (s_decal_vertex_cache_view *)table;
}
