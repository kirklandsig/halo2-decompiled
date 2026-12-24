// @flags /O2 /Gr
#include "handles_storage.h"
/* GAME_STATE_MODULE_CALLBACKS.CPP: the game module callbacks of the table at 0x46e320
   (batch 18-4); every entry takes one dword on the stack */

#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include <new>
#include "game_state_memory.h"
#include "globals.h"
#include "game_state_module_callbacks.h"
#include "object_iterator.h"
#include "sound_playback.h"

/* ---- types ---- */

struct s_object
{
	byte unknown00[0xcc];
	long unknownCC;
};

struct s_simulation_world
{
	byte unknown00[8];
	long state;
	byte unknown0c[0x22];
	byte flag2e;
};

struct s_sound_system_clock_view
{
	byte unknown00[0x78];
	byte flag78;
	byte unknown79[2];
	byte flag7b;
	byte unknown7c;
	byte flag7d;
	byte unknown7e[2];
	long unknown80;
	long unknown84;
	byte unknown88[0x1f8 - 0x88];
	long unknown1f8;
	byte unknown1fc[4];
	long unknown200;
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
	word flag5 : 1;
	word flag6 : 1;
	word flag7 : 1;
	word flag8 : 8;
};

struct s_element_18
{
	byte unknown00[3];
	byte state;
	s_element_18_flags flags;
	byte unknown06[6];
	long value;
	byte unknown10[8];
};

struct s_element_40
{
	byte unknown00[4];
	long table_index;
	byte unknown08[0x30];
	long datum_index;
	byte unknown3c[4];
};

struct s_tag_iterator
{
	long unknown00;
	long unknown04;
	long unknown08;
	long index;
	dword signature;
};


struct s_unknown_5c;
s_unknown_5c *sound_class_by_index(short index);

/* ---- globals ---- */

byte g_4cf771;
byte g_4cf772;
byte g_4cf77b;
s_sound_system_clock_view *g_4e6380;
s_record_pool *g_4e637c;
s_looping_sound_globals *g_4ed288;

void decal_delete_group(long decal_index);

// Deletes the decal group whose vertices were in a cache block that is being thrown out.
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

// Tells whether the decal that owns a cache block is flagged to be kept.
// @retail 0x43850
long __stdcall decal_vertex_cache_block_is_busy(long index)
{
	long handle = g_handles_storage.handles[index & 0xffff];
	byte *entry = (byte *)g_4ea950->data + (handle & 0xffff) * 0x40;
	word flags = entry[2];
	return (flags & 1) || (flags & 2);
}
byte g_4ea934;
byte g_4ea936;
byte g_4e6388;
s_record_pool *g_51ebfc;
s_record_pool *g_51ec00;
long g_47f04c = NONE;
byte g_47f059 = 1;
s_havok_body_observer_list *g_47f048;
void *g_51ecac;

#define GAME_MODE (g_4e6948->mode)
#define ELEMENT(array, type, datum) ((type *)((array)->data + sizeof(type) * ((datum) & 0xffff)))

/* ---- the table ---- */

void __stdcall havok_before_save_or_load(dword flags);
void __stdcall simulation_before_save(dword flags);
void __stdcall local_cameras_store_clusters(dword flags);
void __stdcall player_request_state_before_save(dword flags);
void __stdcall havok_after_save_or_load(dword flags);
void __stdcall game_state_memory_make_writable(dword flags);
void __stdcall object_looping_sounds_before_load(dword flags);
void __stdcall movie_stop_before_load(dword flags);
void __stdcall simulation_before_load(dword flags);
void __stdcall game_state_allocator_after_load(dword flags);
void __stdcall sounds_after_load(dword flags);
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
void __stdcall hud_messages_after_load(dword flags);

game_module_proc g_46e320[30] =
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

	object_iterator_new(&iteration.iterator, 0, 0);
	for (iteration.object = object_advance_walk(&iteration.iterator); iteration.object; iteration.object = object_advance_walk(&iteration.iterator))
		iteration.object->unknownCC = NONE;
}

// Sets the callbacks of the decal vertex cache again after a load.
// @retail 0x43970
void __stdcall decal_vertex_cache_after_load(dword flags)
{
	g_509448->proc20 = decal_vertex_cache_on_block_delete;
	g_509448->proc24 = decal_vertex_cache_block_is_busy;
}

// Notes that a load of the game state has begun, so that nothing is sent to other machines meanwhile.
// @retail 0x67fb0
void __stdcall simulation_before_load(dword flags)
{
	g_4cf77b = 1;
}

struct s_game_options_mode_view
{
	byte field_0[0xc];
	signed long field_c : 8;
};

// Joins the simulation to the loaded state, starting it anew as a local game when a saved copy was loaded.
// @retail 0x67fc0
void __stdcall simulation_after_load(dword flags)
{
	if (flags & 4)
	{
		network_session_manager_reset();
		s_simulation_world *world;
		if (GAME_MODE == 1 && (world = g_4cf77c)->state == 1)
		{
			simulation_world_disconnect((c_simulation_world_state *)world);
			g_4cf772 = 0;
			g_4cf771 = 0;
		}
		else
		{
			simulation_leave_map();
			if (GAME_MODE == 4)
			{
				GAME_MODE = 5;
				void *proc = g_55e4d0[g_4e9ae8->engine_index];
				if (proc)
					game_engine_on_authority_change(proc);
			}
			s_game_options_mode_view *local_0 = (s_game_options_mode_view *)g_4e6948;
			long local_1 = local_0->field_c;
			if (local_1 >= 4 && local_1 <= 5)
			{
				game_engine_clear_simulation_entities();
				objects_detach_simulation_entities();
				breakable_surface_forget_groups();
			}
			GAME_MODE = 1;
			simulation_begin_map();
		}
	}
	((c_simulation_world_state *)g_4cf77c)->clear_players();
	simulation_watcher_after_game_state_load(g_4cf780, flags);
	simulation_world_rebuild_players(g_4cf77c);
	g_4cf77b = 0;
}

// Has the next update tell the other machines to gather their game state for a save at the same moment.
// @retail 0x68090
void __stdcall simulation_before_save(dword flags)
{
	if (g_4cf770 && !(flags & 1))
	{
		long state = g_4cf77c->state;
		if (state != 3 && state != 5)
			g_4cf77c->flag2e = 1;
	}
}

static __forceinline void game_state_memory_set_protection(byte *arg_0)
{
	XPhysicalProtect(arg_0, 0x3be000, PAGE_READWRITE);
	XPhysicalProtect(arg_0 + 0x3be000, 0x40000, PAGE_READWRITE | PAGE_WRITECOMBINE);
}

// Makes the memory of the game state writable before a load.
// @retail 0x123b00
void __stdcall game_state_memory_make_writable(dword flags)
{
	game_state_memory_set_protection(game_state_globals.base_address);
}

// Notes the game time of the loaded state and clears the pause flag.
// @retail 0x124620
void __stdcall game_state_time_after_load(dword flags)
{
	game_state_globals.game_time = g_510c54->game_time;
	g_510c54->unknown01 = 0;
}

// Builds the game state's allocator again in place, as the loaded one is not valid in this run.
// @retail 0x124750
void __stdcall game_state_allocator_after_load(dword flags)
{
	new (g_510c2c) c_game_state_allocator;
}

void sound_system_pause_or_resume(long value);

// Ends the playing sounds after a load, but for the ones a revert keeps, and restarts the sound clock.
// @retail 0x1264c0
void __stdcall sounds_after_load(dword flags)
{
	bool b = (flags >> 5) & 1;
	bool a = (flags >> 6) & 1;


	/* neither pause (0) nor resume (1): only clears the paused flag */
	if (!b)
		sound_system_pause_or_resume(2);

	if (g_4e6380->flag78)
	{
		long datum;

		sound_effects_delete_all();
		datum = data_datum_index(g_4e637c, record_pool_get_next_used_index(g_4e637c, 0));
		while (datum != NONE)
		{
			s_sound_playback *playback = SOUND_PLAYBACK_GET(datum);
			bool remove = true;

			if (b)
			{
				long type = *((char *)g_4e3b44[playback->definition_index & 0xffff].flags + 2);
				bool special = (short)type == 0x20 || (short)type == 0x26;

				if (special)
				{
					if (type == 0x26)
						remove = !a;
					else
						remove = false;
				}
				else if ((1 << playback->state) & 0x1e)
				{
					if (((byte *)sound_class_by_index(type))[0x4c] == 1)
						remove = false;
				}
			}

			if (remove)
				sound_playback_stop(datum, 10);
			else
				SOUND_PLAYBACK_GET(datum)->start_time = NONE;

			datum = data_datum_index(g_4e637c, record_pool_get_next_used_index(g_4e637c, datum == NONE ? 0 : (datum & 0xffff) + 1));
		}

		if (!b)
			sound_driver_stop_all_channels();
		else
			sound_system_update_while_waiting();
	}

	dword ticks = GetTickCount();
	s_sound_system_clock_view *globals = g_4e6380;
	globals->unknown80 = ticks;
	globals->unknown1f8 = NONE;
	globals->unknown200 = NONE;
	globals->unknown84 = 0;
	g_4ed288->value20 = 0;
	g_4ed288->value24 = 0;
	if (!b)
		looping_sounds_delete_all();
}

// Matches the players of a loaded saved copy to the controllers and profiles signed in now.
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

// Resets the camera mode of each local player after a load and applies the scripted camera setting again.
// @retail 0x155360
void __stdcall camera_modes_after_load(dword flags)
{
	camera_modes_reset();
	camera_scripting_set_enabled(*g_4e8c34);
}

// Closes the movie that is playing and frees its memory before a load.
// @retail 0x155f10
void __stdcall movie_stop_before_load(dword flags)
{
	if (g_4e9188.initialized)
	{
		if (g_4e9188.movie)
		{
			function_3e2ff0(g_4e9188.movie);
			g_4e9188.movie = 0;
		}
		bink_release_memory();
		if (g_4e9188.flag1)
		{
			g_4e9188.flag1 = 0;
			g_4e6388 = 0;
		}
	}
}

// Stores the active level part and the cluster of each local player's camera before a save.
// @retail 0x16eff0
void __stdcall local_cameras_store_clusters(dword flags)
{
	if ((bool)((~(flags >> 4)) & 1))
	{
		long i;

		g_510c70[0] = g_4686c4;
		for (i = 0; i < 4; i++)
		{
			bool valid = false;

			g_510c70[i + 1] = NONE;
			if (i != NONE)
				valid = g_4e8c20->entries[i] != NONE;
			if (valid)
			{
				s_location location;

				location_find_for_position(&location, (point3f const *)&g_4e9bd4[i].state);
				g_510c70[i + 1] = location.cluster_index;
			}
		}
	}
}

// Resets the camera of each local player after a load and has the next view request all it may see.
// @retail 0x16f090
void __stdcall local_cameras_after_load(dword flags)
{
	g_4ea934 = 1;
	for (long i = 0; i < 4; i++)
		camera_observer_reset(&g_4e9bd4[i]);
}

// Has the first frames after a load wait for textures and geometry, except in network games.
// @retail 0x16f0c0
void __stdcall resource_loading_wait_after_load(dword flags)
{
	long mode = g_4e6948->mode;

	if (mode < 2 || mode > 5)
		g_4ea936 = 1;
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

// Links the cache blocks to the decals of the loaded state again.
// @retail 0x17d190
void __stdcall decal_vertex_cache_restore_owners(dword flags)
{
	if (g_4ea950->valid)
	{
		s_record_pool_iterator iterator;

		iterator.data = g_4ea950;
		iterator.index = NONE;
		while (record_pool_iterator_next_used(&iterator))
		{
			s_element_40 *element = ELEMENT(g_4ea950, s_element_40, iterator.datum_index);

			if (element->datum_index == iterator.datum_index)
				g_handles_storage.handles[element->table_index & 0xffff] = iterator.datum_index;
		}
	}
}

// Marks the active looping sound of each tag as no longer active before a load or at the end of a map.
// @retail 0x1889d0
void __stdcall object_looping_sounds_before_load(dword flags)
{
	s_record_pool *array = g_4ed28c;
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
					other_element->flags.flag5 = 0;
			}
		}

		datum = data_datum_index(array, data_find_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}
}

/* releases the deleted looping sounds and the active ones a reset ends (with flags bit 6 the
   ones whose tag has an effect of type 0x20 or 0x26 stay), clears the tags' entries at +0x4c of
   g_51ebd4 and the sound globals, and with flags bit 5 updates the listeners once */
// @retail 0x188ac0
void __stdcall object_looping_sounds_after_load(dword flags)
{
	bool a = (flags >> 6) & 1;
	long datum = data_datum_index(g_4ed28c, record_pool_get_next_used_index(g_4ed28c, 0));
	s_tag_iterator iterator;
	long tag_datum;
	s_looping_sound_globals *globals;

	while (datum != NONE)
	{
		s_element_18 *element = ELEMENT(g_4ed28c, s_element_18, datum);

		if (element->state == 2)
			record_pool_release(g_4ed28c, datum);
		else
		{
			word flags5 = *(word const *)&element->flags;
			if ((bool)((flags5 >> 5) & 1))
			{
				long value = element->value;
				if (!(looping_sound_has_detached_track(value) && a))
				{
					if ((bool)((flags5 >> 6) & 1) || (*(byte *)g_4e3b44[value & 0xffff].flags & 2))
						record_pool_release(g_4ed28c, datum);
					else
						looping_sound_set_active_instance(value, datum);
				}
			}
		}

		datum = data_datum_index(g_4ed28c, data_find_index(g_4ed28c, datum == NONE ? 0 : (datum & 0xffff) + 1));
	}

	iterator.index = 0;
	iterator.signature = 0x736e6421;
	while ((tag_datum = cache_list_find_next(&iterator)) != NONE)
	{
		byte *definition = (byte *)g_4e3b44[tag_datum & 0xffff].flags;

		if (definition[0xc] != 0xff)
		{
			long *entry = (long *)(g_51ebd4->entries + (char)definition[0xc] * 0x1c);

			if (entry)
			{
				entry[4] = NONE;
				entry[5] = 0;
				entry[6] = 0;
			}
		}
	}

	globals = g_4ed288;
	sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
	memset(globals->slots, 0xff, 0x100);
	sound_effect_tracks_restore();
	if ((flags & 0x20) && !g_4ed288->flag241)
		sound_listener_update_environments(3.4028235e38f);
	g_4ed288->flag241 = 0;
}

// Takes the physics bodies of the objects, and if asked the level, out of the world before a save or load.
// @retail 0x1c3540
void __stdcall havok_before_save_or_load(dword flags)
{
	if (!(flags & 1))
	{
		havok_objects_detach_all();
		record_pool_release_all(g_51ebfc);
		record_pool_release_all(g_51ec00);
		g_47f058 = false;
	}
	if (flags & 2)
	{
		havok_bsp_remove_body();
		havok_bsp_release_references();
		g_47f059 = 0;
	}
	g_47f04c++;
}

// Puts the physics bodies of the objects, and if asked the level, back in the world after a save or load.
// @retail 0x1c3590
void __stdcall havok_after_save_or_load(dword flags)
{
	g_47f04c--;
	if (flags & 2)
	{
		g_47f059 = 1;
		havok_bsp_create_structure_shapes();
		havok_world_add_entity(g_47f048, 0);
		g_47f048->havok_body_add_contact_listener((long)g_51ecac);
	}
	if (!(flags & 1))
	{
		g_47f058 = true;
		havok_objects_rebuild();
	}
}

// Sets the hash and compare callbacks of the table of firing position owners again after a load.
// @retail 0x1c7f80
void __stdcall firing_position_owners_after_load(dword flags)
{
	g_557c6c->proc2c = firing_position_hash_owner_key;
	g_557c6c->proc30 = firing_position_is_same_key;
}

// Copies the changed request flags of each local player to the player's profile before a save.
// @retail 0x1e6af0
void __stdcall player_request_state_before_save(dword flags)
{
	player_request_state_save_profiles(0);
}

// Cancels a checkpoint in progress after a load, unless told to keep it.
// @retail 0x226030
void __stdcall checkpoint_sequence_after_load(dword flags)
{
	if (!(flags & 0x80))
		g_4701ec.stage = 0;
}




s_handles_storage g_handles_storage;

#include "crc.h"
#include "physical_memory.h"
extern D3DResource *g_509444;

// Allocates the vertex memory of the decals and the cache that manages it, with room for 1024 blocks.
// @retail 0x43890
void decal_vertex_cache_initialize()
{
    byte *state = (byte *)VirtualAlloc(0, 12, 0x101000, PAGE_READWRITE);
    if (!state) GetLastError();
    *(long *)state = 1;
    g_509444 = (D3DResource *)state;
    long size = 0x14000;
    game_state_globals.unknown8 += size;
    byte *buffer = (byte *)game_state_globals.base_address + 0x3fe000 - game_state_globals.unknown8;
    crc32_add_bytes(&game_state_globals.allocation_size_checksum, &size, 4);
    *(byte **)(state + 4) = buffer;
    *(long *)(state + 8) = 0;
    if ((*(long *)state & 0x70000) != 0x20000) buffer = (byte *)((dword)buffer & 0x0fffffff);
    c_data_allocator *allocator = g_510c2c;
    *(byte **)(state + 4) = buffer;
    void *table = g_510c2c->allocate(0x613c);
    physical_memory_allocator_setup((s_physical_object *)table, "decal vertex cache", 0x500, 6, 1024,
        decal_vertex_cache_on_block_delete, (physical_block_busy_proc)decal_vertex_cache_block_is_busy, 0, allocator);
    memset(g_handles_storage.handles, 0xff, 1024 * sizeof(dword));
    g_509448 = (s_decal_vertex_cache_view *)table;
}
