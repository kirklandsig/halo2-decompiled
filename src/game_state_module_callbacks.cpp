// @flags /O2 /Gr
/* The module callbacks of the game state: what each part of the game does before the state is saved or loaded
   and what it sets right afterwards. g_game_state_module_callback_table lists them in their order. The file
   also makes the cache that holds the vertices of the decals. */

#include "tag_groups.h"
#include "object_kinds.h"
#include "handles_storage.h"
#include "havok_bsp_references.h"
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include <new>
#include "game_state_memory.h"
#include "globals.h"
#include "game_state_module_callbacks.h"
#include "object_iterator.h"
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
#include "havok_object_teardown.h"
#include "sound_class_definitions.h"
#include "sound_permutation_timing.h"
#include "havok_entity_insertion.h"
#include "player_hints.h"
#include "game_engine_defaults.h"
#include "record_pool.h"
#include "decal_records.h"
#include "firing_position_scoring.h"
#include "hud_messages_after_load.h"

/* an object; the value at +0xcc is its cached render state, or -1 */
struct s_object
{
	byte unknown00[0xcc];
	long render_state_index;
};

/* the start of the simulation world (c_simulation_world_state) */
struct s_simulation_world
{
	byte unknown00[8];
	long state;
	byte unknown0c[0x22];
	byte save_sync_pending;
};

/* the fields of the sound system that are read here */
struct s_sound_system_clock_view
{
	byte unknown00[0x78];
	byte initialized;
	byte unknown79[2];
	byte flag7b;
	byte unknown7c;
	byte flag7d;
	byte unknown7e[2];
	long last_tick_time;
	long clock_milliseconds;
	byte unknown88[0x1f8 - 0x88];
	long ambience_index;
	byte unknown1fc[4];
	long previous_ambience_index;
};

struct s_element_bc
{
	byte unknown00[2];
	byte kind;
	byte unknown03[9];
	long object_index;
	byte unknown10[0x7c];
	long unknown8c;
	byte unknown90[0x2c];
};

struct s_element_18_flags
{
	word flag0 : 1;
	word flag1 : 1;
	word flag2 : 1;
	word flag3 : 1;
	word flag4 : 1;
	word is_active_for_tag : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 8;
};

/* a looping sound (g_object_looping_sounds); value is its tag index, and state 2 means that it is ending */
struct s_element_18
{
	byte unknown00[3];
	byte state;
	s_element_18_flags flags;
	byte unknown06[6];
	long value;
	byte unknown10[8];
};

/* a decal (g_decals); table_index is its block in the vertex cache, datum_index the first of its group */
struct s_element_40
{
	byte unknown00[4];
	long table_index;
	byte unknown08[0x30];
	long datum_index;
	byte unknown3c[4];
};

/* a walk over all tags with the signature, from index on */
struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long unknown08;
	long index;
	dword signature;
};

struct s_unknown_5c;

byte g_simulation_halt_requested;
byte g_simulation_halted;
byte g_simulation_loading_game_state;
s_sound_system_clock_view *g_sound_system_globals;
s_record_pool *g_sound_sources;
s_looping_sound_globals *g_object_looping_sound_globals;

// The decal vertex cache calls this when it throws a block out: deletes the group of decals drawn with it.
// @retail 0x43820
void __stdcall decal_vertex_cache_on_block_delete(long index)
{
	dword *entry = g_handles_storage.handles + (index & 0xffff);
	if (*entry != NONE)
	{
		decal_delete_group(*entry);
		*entry = NONE;
	}
}

// Tells the decal vertex cache which blocks it must keep: those of protected (1) and permanent (2) decals.
// @retail 0x43850
long __stdcall decal_vertex_cache_block_is_busy(long index)
{
	long handle = g_handles_storage.handles[index & 0xffff];
	byte *entry = (byte *)g_decals->data + (handle & 0xffff) * 0x40;
	word flags = entry[2];
	return (flags & 1) || (flags & 2);
}

byte g_camera_observer_was_reset;
byte g_resource_loading_full_wait_requested;
byte g_main_time_vblank_sync_overridden;
s_record_pool *g_impacts;
s_record_pool *g_impact_arrays;
/* -1 without a physics world, 0 while it runs, more while a save or a load keeps bodies out of it */
long g_havok_save_load_depth = NONE;
byte g_havok_bsp_body_attached = 1;
s_havok_body_observer_list *g_havok_bsp_rigid_body;
void *g_havok_bsp_contact_listener;

#define GAME_MODE (g_current_game->simulation_mode)
#define ELEMENT(array, type, datum) ((type *)((array)->data + sizeof(type) * ((datum) & 0xffff)))

void __stdcall havok_before_save_or_load(dword flags);
void __stdcall simulation_before_save(dword flags);
void __stdcall local_cameras_store_clusters(dword flags);
void __stdcall player_request_state_before_save(dword flags);
void __stdcall havok_after_save_or_load(dword flags);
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

/* The callbacks in the order they run: 0 to 3 before a save, 4 after it, 5 to 9 before a load and 10 to 29
   after it. Sending the state to a machine that joins counts as a save. Each gets the same bits:
     0x01  leave the physics of the objects alone, and do not have other machines take part in the save
     0x02  take the physics body of the level out of the world as well, and put it back
     0x04  the state comes from a profile or a core file, so it goes on as a game without the network
     0x08  give the loaded players to the controllers and profiles in use now
     0x10  leave the stored camera clusters as they are
     0x20  a revert that lets some of the sounds go on
     0x40  let the cinematic music go on
     0x80  keep a checkpoint that waits to be saved
   No caller sets 0x01, 0x02, 0x10 or 0x80. */
game_module_proc g_game_state_module_callback_table[30] =
{
	havok_before_save_or_load,
	simulation_before_save,
	local_cameras_store_clusters,
	player_request_state_before_save,
	havok_after_save_or_load,
	havok_before_save_or_load,
	game_state_memory_make_writable,
	object_looping_sounds_before_load,
	movie_stop_before_load,
	simulation_before_load,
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
	havok_after_save_or_load,
	firing_position_owners_after_load,
	decal_vertex_cache_restore_owners,
	resource_loading_wait_after_load,
	checkpoint_sequence_after_load,
};

// Makes every object forget its cached render state after a load.
// @retail 0x3d380
void __stdcall object_render_states_after_load(dword flags)
{
	struct { s_object *object; s_object_table_cursor iterator; } iteration;

	object_iterator_new(&iteration.iterator, k_object_iterator_all_types, 0);
	for (iteration.object = object_advance_walk(&iteration.iterator); iteration.object; iteration.object = object_advance_walk(&iteration.iterator))
		iteration.object->render_state_index = NONE;
}

// Sets the callbacks of the decal vertex cache again, as the cache lies in the game state.
// @retail 0x43970
void __stdcall decal_vertex_cache_after_load(dword flags)
{
	g_decal_vertex_cache->on_block_evict = decal_vertex_cache_on_block_delete;
	g_decal_vertex_cache->busy_proc = decal_vertex_cache_block_is_busy;
}

// Notes that a load has begun. Until it ends, players that change are not reported to the simulation world.
// @retail 0x67fb0
void __stdcall simulation_before_load(dword flags)
{
	g_simulation_loading_game_state = 1;
}

struct s_game_options_mode_view
{
	byte field_0[0xc];
	signed long simulation_mode : 8;
};

// Brings the simulation in line with the loaded state: the world and its watcher take over the machines and
// players in it. With flag 4 the game goes on without the network. Then a world that was local already (mode
// and state 1) only drops its connections, and any other is started anew.
// @retail 0x67fc0
void __stdcall simulation_after_load(dword flags)
{
	if (flags & 4)
	{
		network_session_manager_reset();
		s_simulation_world *world;
		if (GAME_MODE == 1 && (world = g_simulation_shared_game)->state == 1)
		{
			simulation_world_disconnect((c_simulation_world_state *)world);
			g_simulation_halted = 0;
			g_simulation_halt_requested = 0;
		}
		else
		{
			simulation_leave_map();
			if (GAME_MODE == 4)
			{
				/* this machine takes over the match that it followed */
				GAME_MODE = 5;
				void *proc = g_game_engine_table[g_multiplayer_match_state->engine_index];
				if (proc)
					game_engine_on_authority_change(proc);
			}
			s_game_options_mode_view *options_view = (s_game_options_mode_view *)g_current_game;
			long simulation_mode = options_view->simulation_mode;
			if (simulation_mode >= 4 && simulation_mode <= 5)
			{
				game_engine_clear_simulation_entities();
				objects_detach_simulation_entities();
				breakable_surface_forget_groups();
			}
			GAME_MODE = 1;
			simulation_begin_map();
		}
	}
	((c_simulation_world_state *)g_simulation_shared_game)->clear_players();
	simulation_watcher_after_game_state_load(g_simulation_session_tracker, flags);
	simulation_world_rebuild_players(g_simulation_shared_game);
	g_simulation_loading_game_state = 0;
}

// Marks the next tick update, so that the machines that follow this one run the callbacks of a save at the
// same tick. A world in state 3 or 5 follows another machine itself and marks nothing.
// @retail 0x68090
void __stdcall simulation_before_save(dword flags)
{
	if (g_simulation_initialized && !(flags & 1))
	{
		long state = g_simulation_shared_game->state;
		if (state != 3 && state != 5)
			g_simulation_shared_game->save_sync_pending = 1;
	}
}

/* the part for the processor, then the part for the graphics device */
static __forceinline void game_state_memory_set_protection(byte *base_address)
{
	XPhysicalProtect(base_address, 0x3be000, PAGE_READWRITE);
	XPhysicalProtect(base_address + 0x3be000, 0x40000, PAGE_READWRITE | PAGE_WRITECOMBINE);
}

// Makes the memory of the game state writable before a load.
// @retail 0x123b00
void __stdcall game_state_memory_make_writable(dword flags)
{
	game_state_memory_set_protection(game_state_globals.base_address);
}

// Notes the tick of the loaded state, by which hs_checkpoint_is_current tells that the game has just gone
// back to it, and ends a pause.
// @retail 0x124620
void __stdcall game_state_time_after_load(dword flags)
{
	game_state_globals.game_time = g_game_time_globals->game_time;
	g_game_time_globals->is_paused = 0;
}

// Makes the allocator of the game state again in its place, as it lies in the memory that a load overwrites.
// @retail 0x124750
void __stdcall game_state_allocator_after_load(dword flags)
{
	new (g_game_state_allocator) c_game_state_allocator;
}

// Resets the sound clock and stops playback unless flag 0x20 allows it to continue. That flag keeps class
// 0x20 and, with flag 0x40, class 0x26. Other classes need a 1 at offset 0x4c and playback state 1 to 4.
// @retail 0x1264c0
void __stdcall sounds_after_load(dword flags)
{
	bool b = (flags >> 5) & 1;
	bool a = (flags >> 6) & 1;

	/* neither pause (0) nor resume (1): only clears the paused flag */
	if (!b)
		sound_system_pause_or_resume(2);

	if (g_sound_system_globals->initialized)
	{
		long datum;

		sound_effects_delete_all();
		datum = data_datum_index(g_sound_sources, record_pool_get_next_used_index(g_sound_sources, 0));
		while (datum != NONE)
		{
			s_sound_playback *playback = SOUND_PLAYBACK_GET(datum);
			bool remove = true;

			if (b)
			{
				long type = *((char *)g_tag_instances[playback->definition_index & 0xffff].flags + offsetof(s_sound_definition, sound_class_index));
				bool special = (short)type == _sound_class_music || (short)type == _sound_class_cinematic_music;

				if (special)
				{
					if (type == _sound_class_cinematic_music)
						remove = !a;
					else
						remove = false;
				}
				else if ((1 << playback->state) & k_sound_looping_state_mask)
				{
					if (((byte *)sound_class_by_index(type))[offsetof(s_sound_class_settings, send_mode)] == _sound_class_send_split)
						remove = false;
				}
			}

			if (remove)
				sound_playback_stop(datum, _sound_stop_group_dropped);
			else
				SOUND_PLAYBACK_GET(datum)->start_time = NONE;

			datum = data_datum_index(g_sound_sources, record_pool_get_next_used_index(g_sound_sources, datum == NONE ? 0 : (datum & 0xffff) + 1));
		}

		if (!b)
			sound_driver_stop_all_channels();
		else
			sound_system_update_while_waiting();
	}

	dword ticks = GetTickCount();
	s_sound_system_clock_view *globals = g_sound_system_globals;
	globals->last_tick_time = ticks;
	globals->ambience_index = NONE;
	globals->previous_ambience_index = NONE;
	globals->clock_milliseconds = 0;
	g_object_looping_sound_globals->latest_sound_end_time = 0;
	g_object_looping_sound_globals->ducking_end_time = 0;
	if (!b)
		looping_sounds_delete_all();
}

// With flag 8, gives the players of the loaded state to the controllers and profiles that are signed in now.
// @retail 0x14b660
void __stdcall players_rebind_after_load(dword flags)
{
	struct
	{
		long a[2];
		long b;
		byte c[0xe40];
	} locals;

	if (flags & 8)
	{
		player_slots_list_local_players(locals.c, locals.a, &locals.b);
		players_rebind_to_controllers(locals.a, locals.c);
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

// Closes the movie that plays, gives its memory back and restores the usual frame timing before a load.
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

// Saves the structure BSP and local camera clusters unless flag 0x10 is set. In the same BSP, a player
// who has spawned but has no unit can request resources around the saved cluster.
// @retail 0x16eff0
void __stdcall local_cameras_store_clusters(dword flags)
{
	if ((bool)((~(flags >> 4)) & 1))
	{
		long i;

		g_camera_observer_saved_clusters[0] = g_scenario_loaded_structure;
		for (i = 0; i < 4; i++)
		{
			bool valid = false;

			g_camera_observer_saved_clusters[i + 1] = NONE;
			if (i != NONE)
				valid = g_local_player_assignments->entries[i] != NONE;
			if (valid)
			{
				s_location location;

				location_find_for_position(&location, (point3f const *)&g_camera_observer_cameras[i].state);
				g_camera_observer_saved_clusters[i + 1] = location.cluster_index;
			}
		}
	}
}

// Resets each local camera. Outside a cutscene, the next camera update requests resources for visible
// clusters instead of just adjacent ones.
// @retail 0x16f090
void __stdcall local_cameras_after_load(dword flags)
{
	g_camera_observer_was_reset = 1;
	for (long i = 0; i < 4; i++)
		camera_observer_reset(&g_camera_observer_cameras[i]);
}

// Outside network modes, requests three frames of priority for textures and geometry, with a wait on
// the last frame. Multiplayer ignores the request.
// @retail 0x16f0c0
void __stdcall resource_loading_wait_after_load(dword flags)
{
	long mode = g_current_game->simulation_mode;

	if (mode < 2 || mode > 5)
		g_resource_loading_full_wait_requested = 1;
}

/* the next used index at or after index, or NONE */
static __forceinline long record_pool_next_used_index(s_record_pool *array, long index)
{
	if (index >= 0 && index < array->high_water_index)
	{
		long count = array->high_water_index;
		dword *bits = array->bitmap;

		do
		{
			if (bits[index >> 5] & (1 << (index & 0x1f)))
				return index;
			index++;
		} while (index < count);
	}
	return NONE;
}

/* steps the iterator to the next used datum; its address, or NULL at the end */
static __forceinline byte *record_pool_iterator_next_used(s_record_pool_iterator *iterator)
{
	s_record_pool *array = iterator->data;
	long index = record_pool_next_used_index(array, iterator->index + 1);

	if (index == NONE)
		return NULL;

	byte *datum = array->data + array->size * index;

	iterator->index = index;
	iterator->datum_index = (*(short *)datum << 16) | index;
	return datum;
}

// Fills in again which decal owns each block of the vertex cache, as g_handles_storage is not in the game
// state. The decals of a group share a block, and its owner is the first of them.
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
			s_element_40 *element = ELEMENT(g_decals, s_element_40, iterator.datum_index);

			if (element->datum_index == iterator.datum_index)
				g_handles_storage.handles[element->table_index & 0xffff] = iterator.datum_index;
		}
	}
}

// Before a load and at the end of a map, unmarks the looping sound that is the active one of its tag.
// @retail 0x1889d0
void __stdcall object_looping_sounds_before_load(dword flags)
{
	s_record_pool *array = g_object_looping_sounds;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

	while (datum != NONE)
	{
		s_element_18 *element = ELEMENT(array, s_element_18, datum);

		if (looping_sound_find_by_tag(element->value) == datum)
		{
			long value = element->value;
			long other = looping_sound_find_by_tag(value);
			if (other != NONE)
			{
				s_element_18 *other_element = ELEMENT(array, s_element_18, other);
				if (other_element->value == value)
					other_element->flags.is_active_for_tag = 0;
			}
		}

		datum = data_datum_index(array, data_find_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}
}

// Frees ending loops and leaves active loops with detached tracks alone if flag 0x40 is set.
// For other active loops, instance bit 6 or tag bit 1 frees the loop. Otherwise the tag regains its
// active instance.
// @retail 0x188ac0
void __stdcall object_looping_sounds_after_load(dword flags)
{
	bool a = (flags >> 6) & 1;
	long datum = data_datum_index(g_object_looping_sounds, record_pool_get_next_used_index(g_object_looping_sounds, 0));
	s_tag_iterator iterator;
	long tag_datum;
	s_looping_sound_globals *globals;

	while (datum != NONE)
	{
		s_element_18 *element = ELEMENT(g_object_looping_sounds, s_element_18, datum);

		if (element->state == 2)
			record_pool_release(g_object_looping_sounds, datum);
		else
		{
			word flags5 = *(word const *)&element->flags;
			if ((bool)((flags5 >> 5) & 1))
			{
				long value = element->value;
				if (!(looping_sound_has_detached_track(value) && a))
				{
					if ((bool)((flags5 >> 6) & 1) || (*(byte *)g_tag_instances[value & 0xffff].flags & 2))
						record_pool_release(g_object_looping_sounds, datum);
					else
						looping_sound_set_active_instance(value, datum);
				}
			}
		}

		datum = data_datum_index(g_object_looping_sounds, data_find_index(g_object_looping_sounds, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}

	/* Clears rate limits referenced by sound tags. Byte 0xc holds the index or 0xff for none. */
	iterator.index = 0;
	iterator.signature = _tag_code_sound;
	while ((tag_datum = cache_list_find_next(&iterator)) != NONE)
	{
		byte *definition = (byte *)g_tag_instances[tag_datum & 0xffff].flags;

		if (definition[0xc] != 0xff)
		{
			long *entry = (long *)(g_sound_globals_definition->rate_limits + (char)definition[0xc] * 0x1c);

			if (entry)
			{
				entry[4] = NONE;
				entry[5] = 0;
				entry[6] = 0;
			}
		}
	}

	/* Restores gains and effect tracks and clears the slots for sounds that play once. */
	globals = g_object_looping_sound_globals;
	sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
	memset(globals->slots, 0xff, 0x100);
	sound_effect_tracks_restore();
	/* Flag 0x20 requests one environment update unless a script suppresses it. */
	if ((flags & 0x20) && !g_object_looping_sound_globals->skip_environment_refresh)
		sound_listener_update_environments(3.4028235e38f);
	g_object_looping_sound_globals->skip_environment_refresh = 0;
}

// Takes the physics bodies of the objects out of the world before a save or a load, unless flag 1 is set.
// With flag 2 it takes out the body of the level too.
// @retail 0x1c3540
void __stdcall havok_before_save_or_load(dword flags)
{
	if (!(flags & 1))
	{
		havok_objects_detach_all();
		record_pool_release_all(g_impacts);
		record_pool_release_all(g_impact_arrays);
		g_havok_components_enabled = false;
	}
	if (flags & 2)
	{
		havok_bsp_remove_body();
		havok_bsp_release_references();
		g_havok_bsp_body_attached = 0;
	}
	g_havok_save_load_depth++;
}

// Puts back into the physics world what havok_before_save_or_load took out with the same flags.
// @retail 0x1c3590
void __stdcall havok_after_save_or_load(dword flags)
{
	g_havok_save_load_depth--;
	if (flags & 2)
	{
		g_havok_bsp_body_attached = 1;
		havok_bsp_create_structure_shapes();
		havok_world_add_entity(g_havok_bsp_rigid_body, 0);
		g_havok_bsp_rigid_body->havok_body_add_contact_listener((long)g_havok_bsp_contact_listener);
	}
	if (!(flags & 1))
	{
		g_havok_components_enabled = true;
		havok_objects_rebuild();
	}
}

// Sets the callbacks of the table of firing position owners again, as the table lies in the game state.
// @retail 0x1c7f80
void __stdcall firing_position_owners_after_load(dword flags)
{
	g_firing_position_owners->hash_proc = firing_position_hash_owner_key;
	g_firing_position_owners->compare_proc = firing_position_is_same_key;
}

// Copies the progress of the hints of each local player to the player's profile before a save. The profile is
// not stored yet.
// @retail 0x1e6af0
void __stdcall player_request_state_before_save(dword flags)
{
	player_hint_state_save_profiles(0);
}

// Cancels a checkpoint that waits for a safe moment, unless flag 0x80 is set.
// @retail 0x226030
void __stdcall checkpoint_sequence_after_load(dword flags)
{
	if (!(flags & 0x80))
		g_checkpoint_sequence_globals.stage = 0;
}

/* the decal that owns each block of the decal vertex cache, or -1 */
s_handles_storage g_handles_storage;

#include "crc.h"
#include "physical_memory.h"
extern D3DResource *g_decal_vertex_buffer;

// Makes the vertex buffer of the decals, whose 0x14000 bytes come from the end of the game state, and the
// cache that hands them out: 0x500 pages of 64 bytes, in at most 1024 blocks.
// @retail 0x43890
void decal_vertex_cache_initialize()
{
    byte *state = (byte *)VirtualAlloc(0, 12, 0x101000, PAGE_READWRITE);
    if (!state) GetLastError();
    *(long *)state = 1;
    g_decal_vertex_buffer = (D3DResource *)state;
    long size = 0x14000;
    game_state_globals.video_bytes_allocated += size;
    byte *buffer = (byte *)game_state_globals.base_address + 0x3fe000 - game_state_globals.video_bytes_allocated;
    crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, 4);
    *(byte **)(state + 4) = buffer;
    *(long *)(state + 8) = 0;
    if ((*(long *)state & 0x70000) != 0x20000) buffer = (byte *)((dword)buffer & 0x0fffffff);
    c_data_allocator *allocator = g_game_state_allocator;
    *(byte **)(state + 4) = buffer;
    void *table = g_game_state_allocator->allocate(0x613c);
    physical_memory_allocator_setup((s_page_cache_allocator *)table, "decal vertex cache", 0x500, 6, 1024,
        decal_vertex_cache_on_block_delete, (physical_block_busy_proc)decal_vertex_cache_block_is_busy, 0, allocator);
    memset(g_handles_storage.handles, 0xff, 1024 * sizeof(dword));
    g_decal_vertex_cache = (s_decal_vertex_cache_view *)table;
}
