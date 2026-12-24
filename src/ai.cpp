// @flags /O2 /Ob1 /arch:SSE /Gr
/* The ai's shared state, its start and end for a map, its records of the players and the creation of
   actors. Also what the rest of the game asks of the ai: who is behind some damage, whether a friend is in
   the line of fire, whether an enemy is too near for a checkpoint, and which actors and squads to give up
   when memory is short. */

#include "base_definitions.h"
#include "segment_sphere.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_state_memory.h"
#include "data_array.h"
#include "actor_shared_records.h"
#include "ai_actor_traversal.h"
#include "object_surface_lighting.h"
#include <string.h>
#include <math.h>

s_ai_player *g_ai_player_records;

void __stdcall biped_get_collision_capsule(long object_index, point3f *center, real *height, real *radius);

/* a body that a shot must not hit; active marks one without height, which is tested as a sphere */
struct s_ai_capsule_view
{
	byte active;
	byte unknown01[3];
	point3f center;
	real axis_x;
	real value14;
	real height;
	long prop_ref_index;
	long object_index;
	real radius;
};

// Makes a shot blocker from the biped's collision capsule, with 0.15 added to its radius. value is the prop
// reference of the biped, or -1.
// @retail 0x1c8940
inline void ai_build_biped_capsule(long value, long object_index, s_ai_capsule_view *capsule)
{
	real height;
	real radius;
	biped_get_collision_capsule(object_index, &capsule->center, &height, &radius);
	capsule->active = height == 0.0f ? 1 : 0;
	vector3f_assign((vector3f *)&capsule->axis_x, 0.0f, 0.0f, height);
	capsule->radius = radius + 0.15f;
	capsule->prop_ref_index = value;
	capsule->object_index = object_index;
}

// @retail 0x1c7fe0
inline void ai_players_reset(void)
{
	long i;

	for (i = 0; i < MAXIMUM_AI_PLAYERS; i++)
	{
		g_ai_player_records[i].player_index = NONE;
		g_ai_player_records[i].unit_index = NONE;
		g_ai_player_records[i].seat_reservation_ticks = 0;
	}
}

// @retail 0x1c7fa0
void ai_globals_clear(void)
{
	memset(g_ai_shared_state, 0, sizeof(s_ai_globals));
	ai_players_reset();
}

// Gives a player a free record in the ai. It does so only in the campaign (state 1).
// @retail 0x1c80f0
void ai_player_add(long player_index)
{
	if (g_current_game_options->state == 1)
	{
		bool added = false;
		long i;

		for (i = 0; i < MAXIMUM_AI_PLAYERS; i++)
		{
			s_ai_player *player = &g_ai_player_records[i];

			if (player->player_index == NONE && !added)
			{
				memset(player, 0, sizeof(s_ai_player));
				player->player_index = player_index;
				player->unit_index = NONE;
				player->reserved_seat_index = NONE;
				player->seat_reservation_ticks = 0;
				added = true;
			}
		}
	}
}

// Enables AI, grenades and vocalizations and rebuilds the AI player records for the new map.
// @retail 0x1c8010
void ai_globals_initialize_for_new_map(void)
{
	s_ai_globals *globals = g_ai_shared_state;
	s_record_pool_iterator iterator;

	memset(globals, 0, sizeof(s_ai_globals));
	globals->enabled = true;
	globals->was_enabled = true;
	globals->first_unassigned_actor_index = NONE;
	globals->grenades_enabled = true;
	globals->vocalizations_enabled = true;
	globals->last_spawned_index = NONE;
	globals->last_player_shot_time = NONE;
	globals->unknown24.clear();
	globals->unknown2c.clear();
	globals->unknown34.clear();
	ai_players_reset();
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		ai_player_add(iterator.datum_index);
	}
}

// @retail 0x1c8150
inline short ai_player_index_get(long player_index)
{
	short index = NONE;
	long i;

	for (i = 0; i < MAXIMUM_AI_PLAYERS; i++)
	{
		if (g_ai_player_records[i].player_index == player_index)
		{
			index = (short)i;
			break;
		}
	}
	return index;
}

// @retail 0x1c8180
s_ai_player *ai_player_get(long player_index)
{
	s_ai_player *player = NULL;
	long index = ai_player_index_get(player_index);

	if (index != NONE)
	{
		player = &g_ai_player_records[index];
	}
	return player;
}

// Cancels the seat reservation of each player whose unit was deleted.
// @retail 0x1c8390
void ai_players_unit_deleted(long unit_index)
{
	long i = 0;

	do
	{
		s_ai_player *player = &g_ai_player_records[i];

		if (player->unit_index == unit_index)
		{
			player->unit_index = NONE;
			player->reserved_seat_index = NONE;
			player->seat_reservation_ticks = 0;
		}
		i++;
	}
	while (i < MAXIMUM_AI_PLAYERS);
}

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long object_get_controlling_parent(long object_index);

struct s_ai_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

/* the unit as ai_resolve_damage_source reads it */
struct s_ai_unit
{
	byte unknown000[0x248];
	long driver_index;
	long gunner_index;
};

struct s_ai_impulse_unit
{
	byte unknown000[0x12c];
	long actor_index;
};

void actor_record_impulse(long actor_index, vector3f const *direction, real magnitude);

// Passes the direction and strength of a damage impulse to the actor controlling the unit.
// @retail 0x1c9e10
void ai_on_unit_damage_impulse(long unit_index, real shake, vector3f const *direction)
{
	if (g_ai_shared_state->active)
	{
		s_ai_impulse_unit *unit = (s_ai_impulse_unit *)((s_ai_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
		if (unit->actor_index != NONE)
			actor_record_impulse(unit->actor_index, direction, shake);
	}
}

bool game_is_team_hostile(short team_a, short team_b);
void actor_yield_vehicle_seat(long player_index, long actor_index);

/* Whether the unit is a player's and not hostile to the actor. If it is and notify is set, the actor is
   told to leave its vehicle seat to the player. */
// @retail 0x1c9500
bool ai_unit_is_friendly_player(long unit_index, long actor_index, bool notify)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (unit_index != NONE)
	{
		s_slot_object_view *unit = object_get(unit_index);

		if (unit->player_index != NONE && !game_is_team_hostile(unit->team, actor->team))
		{
			result = true;
			if (notify)
			{
				actor_yield_vehicle_seat(unit->player_index, actor_index);
			}
		}
	}
	return result;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// Credits damage to the gunner if a is set and a gunner is present. Otherwise it credits the driver
// or, without a driver, the unit itself. Returns -1 if the object is missing or is not a unit.
// @retail 0x1c9580
long ai_resolve_damage_source(long object_index, bool a)
{
	long result = NONE;

	if (object_index != NONE)
	{
		s_ai_unit *unit = (s_ai_unit *)object_try_get(object_index, 3);

		/* This makes the callers read object fields again afterwards, to match the original's code. */
		_ReadWriteBarrier();
		if (unit)
		{
			if (a && unit->gunner_index != NONE)
			{
				result = unit->gunner_index;
			}
			else if (unit->driver_index != NONE)
			{
				result = unit->driver_index;
			}
			else
			{
				result = object_index;
			}
		}
	}
	return result;
}
#pragma function(_ReadWriteBarrier)

/* the ai's settings in the globals tag; the threats are the thresholds for lines of dialogue */
struct s_ai_globals_definition
{
	real facing_enemy_threat;
	byte unknown04[4];
	real off_axis_fire_threat;
	byte unknown0c[4];
	real aimed_fire_threat;
	byte unknown14[4];
	real point_blank_threat;
	byte unknown1c[4];
	real recent_hit_threat;
	real heavy_shield_damage_threat;
	real light_body_damage_threat;
	real heavy_body_damage_threat;
};

struct s_ai_tag_header_globals
{
	byte unknown00[0xc8];
	long ai_globals_count;
	s_ai_globals_definition *ai_globals;
};

/* the actor as ai_build_actor_cluster_mask reads it */
struct s_ai_mask_actor
{
	byte unknown000[0x254];
	short cluster_index;
};

/* Fills a mask with one bit for each of the count clusters, set where an active actor is. */
// @retail 0x1c9b50
bool ai_build_actor_cluster_mask(dword *mask, short count)
{
	memset(mask, 0, ((count + 31) >> 5) * sizeof(dword));
	if (g_ai_shared_state->active)
	{
		s_actor_iterator iterator;
		s_ai_mask_actor *actor;

		actor_iterator_initialize(&iterator, true);
		while ((actor = (s_ai_mask_actor *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (actor->cluster_index >= 0 && actor->cluster_index < count)
			{
				mask[actor->cluster_index >> 5] |= 1 << (actor->cluster_index & 31);
			}
		}
	}
	return true;
}

// Returns the threat that a line of dialogue with this threat level needs, from the globals tag, or 0 when
// there is none.
// @retail 0x1c9e50
real ai_get_threat_threshold(short index)
{
	s_ai_tag_header_globals *globals = (s_ai_tag_header_globals *)g_globals_tag;
	real result = 0.0f;

	if (globals && globals->ai_globals_count > 0)
	{
		s_ai_globals_definition *definition = globals->ai_globals;

		switch (index)
		{
		case 0:
			result = 0.0f;
			break;
		case 1:
			result = definition->facing_enemy_threat;
			break;
		case 2:
			result = definition->off_axis_fire_threat;
			break;
		case 3:
			result = definition->aimed_fire_threat;
			break;
		case 4:
			result = definition->point_blank_threat;
			break;
		case 5:
			result = definition->recent_hit_threat;
			break;
		case 6:
			result = definition->heavy_shield_damage_threat;
			break;
		case 7:
			result = definition->light_body_damage_threat;
			break;
		case 8:
			result = definition->heavy_body_damage_threat;
			break;
		}
	}
	return result;
}

// Converts the probability that something happens within a second to the one for a game tick.
// @retail 0x1c9ee0
real ai_probability_per_tick(real fraction)
{
	if (fraction < 0.0f)
	{
		fraction = 0.0f;
	}
	else if (fraction > 1.0f)
	{
		fraction = 1.0f;
	}
	return 1.0f - (real)pow(1.0f - fraction, g_game_time_globals->rate);
}

// Returns the controlling parent if it is a vehicle, otherwise the original object.
// @retail 0x1caa10
long ai_resolve_vehicle_parent(long object_index)
{
	long parent_index = object_get_controlling_parent(object_index);

	if (((s_ai_object_header *)g_object_headers->data)[parent_index & 0xffff].type != 1)
	{
		parent_index = object_index;
	}
	return parent_index;
}

/* the damage that ai_scale_outgoing_damage scales, which flag 8 allows */
struct s_ai_scale_source
{
	byte unknown00[4];
	byte flags;
};

// Applies a positive outgoing_damage_scale only when the source has flag 8. Returns whether it applied.
// @retail 0x1c8440
bool ai_scale_outgoing_damage(long actor_index, real *value, s_ai_scale_source const *source)
{
	bool result = false;

	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);

		if ((source->flags & 8) && actor->outgoing_damage_scale > 0.0f)
		{
			*value *= actor->outgoing_damage_scale;
			result = true;
		}
	}
	return result;
}

/* the ai's data arrays and blocks of game state (ai_allocate_game_state) */
s_record_pool *g_squad_groups;
s_record_pool *g_joint_command_scripts;
s_record_pool *g_ai_flock_pool;
void *g_ai_trigger_latched_flags;
void *g_ai_scene_started_flags;
void *g_ai_assault_state;
short g_ai_event_audible_source_cluster;

void actor_storage_initialize(void);

struct s_output_entry;
extern s_output_entry *g_path_node_bindings;
struct hash_table;
__declspec(noinline) hash_table *fixed_hash_table_allocate(char const *name, long data_size, long bucket_count,
	dword (__stdcall *hash_proc)(void const *), bool (__stdcall *compare_proc)(void const *, void const *),
	long maximum_count, c_data_allocator *allocator);
long __stdcall firing_position_hash_owner_key(long key);
bool __stdcall firing_position_is_same_key(long a, long b);

// Allocates the actors, the path node bindings and the hash table of the firing positions' owners.
// @retail 0x1dfae0
void actor_storage_initialize(void)
{
	g_actors = data_new_inlined("actor", 0x100, 0x888, 0, g_game_state_allocator);
	g_path_node_bindings = (s_output_entry *)game_state_reserve_block(NULL, NULL, 0x640);
	g_firing_position_owners = (s_firing_position_owner_table *)fixed_hash_table_allocate("actor firing-position owners", 4, 0x400,
		(dword (__stdcall *)(void const *))firing_position_hash_owner_key,
		(bool (__stdcall *)(void const *, void const *))firing_position_is_same_key, 0x100, g_game_state_allocator);
}
void swarm_storage_initialize(void);
void prop_pools_initialize(void);
void squad_storage_initialize(void);
void command_script_pools_initialize(void);
void vocalization_queues_initialize(void);
void ai_initialize_direction_tables(void);
void actor_behavior_tables_initialize(void);
void swarm_unlink_all_creatures(void);
void flock_invalidate_map_storage(void);
void flock_dispose_from_old_bsp(void);

// Allocates everything the ai keeps in the game state.
// @retail 0x1c7790
void ai_allocate_game_state(void)
{
	g_ai_shared_state = (s_ai_globals *)game_state_reserve_block("ai globals", NULL, sizeof(s_ai_globals));
	g_ai_player_records = (s_ai_player *)game_state_reserve_block("ai players", NULL, MAXIMUM_AI_PLAYERS * sizeof(s_ai_player));
	ai_globals_clear();
	actor_storage_initialize();
	swarm_storage_initialize();
	prop_pools_initialize();
	squad_storage_initialize();
	g_ai_trigger_latched_flags = game_state_reserve_block("ai 5044cc", NULL, 0x20);
	g_clumps = data_new_inlined("clump", 20, 0x50, 0, g_game_state_allocator);
	g_joint_states = data_new_inlined("joint state", 20, 0xbc, 0, g_game_state_allocator);
	g_ai_event_audible_source_cluster = NONE;
	g_ai_dynamic_firing_points = data_new_inlined("dynamic firing points", 15, 0x484, 0, g_game_state_allocator);
	command_script_pools_initialize();
	vocalization_queues_initialize();
	g_ai_scene_started_flags = game_state_reserve_block("ai 5044d0", NULL, 0x10);
	ai_initialize_direction_tables();
	actor_behavior_tables_initialize();
	g_ai_flock_pool = data_new_inlined("flocks", 10, 0x28, 0, g_game_state_allocator);
	g_ai_assault_state = game_state_reserve_block("ai 5047f4", NULL, 0x24);
}

// Switches the ai off at the end of a map: all its pools become invalid and the swarms let go of their
// creatures.
// @retail 0x1c7b20
void ai_dispose_from_old_map(void)
{
	if (g_ai_shared_state->active)
	{
		g_squads->valid = false;
		g_squad_groups->valid = false;
		g_clumps->valid = false;
		g_joint_states->valid = false;
		g_command_scripts->valid = false;
		g_joint_command_scripts->valid = false;
		g_ai_dynamic_firing_points->valid = false;
		g_props->valid = false;
		g_prop_references->valid = false;
		g_prop_trackings->valid = false;
		g_actors->valid = false;
		swarm_unlink_all_creatures();
		g_vocalization_records->valid = false;
		flock_invalidate_map_storage();
		g_ai_shared_state->active = false;
	}
}

/* a player (g_player_records) as this file reads it */
struct s_ai_player_datum
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

/* the actor as ai_dismount_other_bsp_riders reads it */
struct s_ai_rider_actor
{
	byte unknown000[0x3e];
	short bsp_index;
};

long object_get_root(long object_index);
bool unit_request_by_type(long unit_index, long type);

/* If the player is seated on a vehicle or biped, requests that riders whose actors belong to
   a BSP other than the one specified by value dismount (request 0x1e). */
// @retail 0x1c7e70
void ai_dismount_other_bsp_riders(long player_index, short value)
{
	s_ai_player_datum *player = &((s_ai_player_datum *)g_player_records->data)[player_index & 0xffff];

	if (player->unit_index != NONE && object_get(player->unit_index)->seat_index != NONE)
	{
		long parent_index = object_get_root(player->unit_index);

		if (parent_index != NONE && ((1 << object_get(parent_index)->type) & 3))
		{
			s_object_child_iterator iterator;

			unit_rider_iterator_begin(&iterator, parent_index);
			while (unit_rider_iterator_next(&iterator))
			{
				long actor_index = object_get(iterator.child_index)->actor_index;

				if (actor_index != NONE && ((s_ai_rider_actor *)actor_get(actor_index))->bsp_index != value)
				{
					unit_request_by_type(iterator.child_index, 0x1e);
				}
			}
		}
	}
}

// Deletes the flocks when a structure bsp is left.
// @retail 0x1c7f60
void ai_clear_structure_flocks(void)
{
	if (g_ai_shared_state->active)
	{
		flock_dispose_from_old_bsp();
	}
}

/* Two scratch buffers that the ai borrows from the visibility queries (g_visibility_query_buffer). While
   one is in use, g_visibility_query_buffer_borrowed is set and the physics' scratch pool, which lies there
   too, is closed. */
struct s_ai_scratch_buffer
{
	bool used;
	byte unknown01[3];
	byte *address;
	long size;
};

#define AI_SCRATCH_BUFFER_COUNT 2
#define AI_SCRATCH_BUFFER_SIZE 0x22974

s_ai_scratch_buffer g_ai_temporary_memory_blocks[AI_SCRATCH_BUFFER_COUNT];
bool g_ai_scratch_buffers_active;
long g_ai_scratch_havok_pool_suspended;
byte *g_visibility_query_buffer;
bool g_visibility_query_buffer_borrowed;

void havok_overflow_pools_dispose(void);
void havok_scratch_pool_initialize(void);

inline bool ai_physics_work_list_running(void)
{
	return g_havok_scratch_pool != NULL;
}

// Hands out one of the two scratch buffers, or null when both are in use.
// @retail 0x1caae0
byte *ai_scratch_buffer_get(void)
{
	byte *result = NULL;
	long i;

	if (!g_ai_scratch_buffers_active)
	{
		byte *address;

		g_ai_scratch_havok_pool_suspended = ai_physics_work_list_running();
		if (g_ai_scratch_havok_pool_suspended)
		{
			havok_overflow_pools_dispose();
		}
		address = g_visibility_query_buffer;
		g_visibility_query_buffer_borrowed = true;
		for (i = 0; i < AI_SCRATCH_BUFFER_COUNT; i++)
		{
			g_ai_temporary_memory_blocks[i].used = false;
			g_ai_temporary_memory_blocks[i].size = AI_SCRATCH_BUFFER_SIZE;
			g_ai_temporary_memory_blocks[i].address = address;
			address += g_ai_temporary_memory_blocks[i].size;
		}
		g_ai_scratch_buffers_active = true;
	}
	for (i = 0; i < AI_SCRATCH_BUFFER_COUNT; i++)
	{
		if (!g_ai_temporary_memory_blocks[i].used)
		{
			g_ai_temporary_memory_blocks[i].used = true;
			result = g_ai_temporary_memory_blocks[i].address;
			break;
		}
	}
	return result;
}

// Takes a scratch buffer back. After the last one the memory returns to its owners.
// @retail 0x1cab80
void ai_scratch_buffer_release(byte *address)
{
	long used_count = 0;
	long i;

	for (i = 0; i < AI_SCRATCH_BUFFER_COUNT; i++)
	{
		if (g_ai_temporary_memory_blocks[i].used)
		{
			if (g_ai_temporary_memory_blocks[i].address == address)
			{
				g_ai_temporary_memory_blocks[i].used = false;
			}
			else
			{
				used_count++;
			}
		}
	}
	if (!used_count)
	{
		g_ai_scratch_buffers_active = false;
		g_visibility_query_buffer_borrowed = false;
		if (g_ai_scratch_havok_pool_suspended)
		{
			havok_scratch_pool_initialize();
		}
	}
}

/* An entry of ai_importance_list_build's list: an actor (kind 1) or a squad (kind 0). importance is a game
   time: when the actor was last put to sleep or the squad was last woken. */
struct s_ai_importance_entry
{
	byte kind;
	long index;
	long importance;
};

#define MAXIMUM_AI_IMPORTANCE_ENTRIES 0x100
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

struct s_ai_importance_list
{
	short count;
	short next_entry_index;
	s_ai_importance_entry entries[MAXIMUM_AI_IMPORTANCE_ENTRIES];
};

/* the actor (g_actors) and the squad (g_squads) as the list reads them; bit 0x80 of the squad's flags is set
   while it is active */
struct s_ai_importance_actor
{
	byte unknown00[9];
	bool is_awake;
	byte unknown0a[0x10 - 0xa];
	long importance;
	byte unknown14[0x20 - 0x14];
	long next_index;
};

struct s_ai_importance_squad
{
	byte unknown00[2];
	byte flags;
	byte unknown03[0xa - 0x3];
	short unit_count;
	byte unknown0c[0x78 - 0xc];
	long importance;
};

typedef bool (__stdcall *t_sort_compare_function)(void const *a, void const *b, void const *context);
void array_quicksort(void *elements, unsigned long count, unsigned long element_size, t_sort_compare_function compare, void const *context);

// Sorts older times first and, for equal times, actors before squads. True means that a goes after b.
// @retail 0x1c86d0
bool __stdcall ai_importance_compare(void const *a, void const *b, void const *context)
{
	s_ai_importance_entry const *entry_a = (s_ai_importance_entry const *)a;
	s_ai_importance_entry const *entry_b = (s_ai_importance_entry const *)b;
	long importance_a = entry_a->importance;
	long importance_b = entry_b->importance;
	bool result;

	if (importance_b < importance_a)
	{
		return true;
	}
	if (importance_b > importance_a)
	{
		return false;
	}
	result = entry_a->kind < entry_b->kind;
	return result;
}

/* laid out like s_squad_actor_iterator (squads.h); walks the actors without a squad */
struct s_ai_importance_actor_iterator
{
	long squad_index;
	long index;
	long next_index;
};

PRIVATE inline void ai_importance_actor_iterator_new(s_ai_importance_actor_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->squad_index = NONE;
		iterator->index = NONE;
		iterator->next_index = g_ai_shared_state->first_unassigned_actor_index;
	}
}

PRIVATE inline s_ai_importance_actor *ai_importance_actor_iterator_next(s_ai_importance_actor_iterator *iterator)
{
	s_ai_importance_actor *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_index != NONE)
	{
		actor = (s_ai_importance_actor *)(g_actors->data + (iterator->next_index & 0xffff) * 0x888);
		iterator->index = iterator->next_index;
		iterator->next_index = actor->next_index;
	}
	return actor;
}

/* walks all squads */
struct s_ai_importance_squad_iterator
{
	s_ai_importance_squad *squad;
	s_record_pool_iterator records;
	long squad_index;
};

PRIVATE inline void ai_importance_squad_iterator_new(s_ai_importance_squad_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->records.data = g_squads;
		iterator->records.index = NONE;
	}
}

PRIVATE __forceinline s_ai_importance_squad *ai_importance_squad_iterator_next(s_ai_importance_squad_iterator *iterator)
{
	s_ai_importance_squad *squad = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *records = iterator->records.data;
		long index = data_find_index(records, iterator->records.index + 1);
		if (index != NONE)
		{
			squad = (s_ai_importance_squad *)(records->data + records->size * index);
			iterator->records.index = index;
			iterator->records.datum_index = (*(short *)squad << 16) | index;
		}
		else
		{
			iterator->records.index = records->maximum_count;
			iterator->records.datum_index = NONE;
		}
		iterator->squad_index = iterator->records.datum_index & 0xffff;
		iterator->squad = squad;
	}
	return squad;
}

// Lists up to 256 sleeping unassigned actors and inactive squads with units for garbage_remove_next_ai_entry.
// Only entries with a recorded time qualify. The oldest times come first, using the last sleep time
// for actors and the last wake time for squads.
// @retail 0x1c8700
void __stdcall ai_importance_list_build(long unused, s_ai_importance_list *list, long unused2)
{
	s_ai_importance_actor_iterator actors;
	s_ai_importance_actor *actor;
	s_ai_importance_squad_iterator iterator;

	list->count = 0;
	list->next_entry_index = 0;
	ai_importance_actor_iterator_new(&actors);
	while ((actor = ai_importance_actor_iterator_next(&actors)) != NULL && list->count < NUMBEROF(list->entries))
	{
		if (!actor->is_awake && actor->importance != NONE)
		{
			list->entries[list->count].kind = 1;
			list->entries[list->count].index = actors.index;
			list->entries[list->count].importance = actor->importance;
			list->count++;
		}
	}
	ai_importance_squad_iterator_new(&iterator);
	s_ai_importance_squad *squad;
	while ((squad = ai_importance_squad_iterator_next(&iterator)) != NULL && list->count < NUMBEROF(list->entries))
	{
		if (!(squad->flags & 0x80) && squad->unit_count > 0 && squad->importance != NONE)
		{
			list->entries[list->count].kind = 0;
			list->entries[list->count].index = iterator.squad_index;
			list->entries[list->count].importance = squad->importance;
			list->count++;
		}
	}
	if (list->count > 0)
	{
		array_quicksort(list->entries, list->count, sizeof(s_ai_importance_entry), ai_importance_compare, NULL);
	}
}

/* the object as ai_object_get_position reads it */
struct s_ai_position_object
{
	byte unknown00[0x14];
	long parent_index;
	byte unknown18[0x30 - 0x18];
	point3f center;
	byte unknown3c[0xaa - 0x3c];
	char type;
	byte unknownab[0xb4 - 0xab];
	long havok_component_index;
};

point3f *object_get_center_of_mass(long object_index, point3f *position);
void unit_get_body_marker_position(long unit_index, point3f *position);

/* The point where the ai looks at an object: the body marker of a biped, vehicle or creature (types 0, 1
   and 12), the center of mass of a loose physics object, otherwise the center. */
// @retail 0x1caa40
void ai_object_get_position(long object_index, point3f *position)
{
	s_ai_position_object *object = (s_ai_position_object *)((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	long type_mask = 1 << object->type;

	if (type_mask & 3)
	{
		unit_get_body_marker_position(object_index, position);
	}
	else if (type_mask & 0x1000)
	{
		unit_get_body_marker_position(object_index, position);
	}
	else if (object->parent_index == NONE && object->havok_component_index != NONE)
	{
		object_get_center_of_mass(object_index, position);
	}
	else
	{
		*position = object->center;
	}
}

/* a prop (g_props) as this file reads it */
struct s_ai_prop_target
{
	byte unknown00[8];
	long object_index;
	byte unknown0c[0x23 - 0xc];
	bool is_hostile;
	byte is_allied;
	bool is_player_controlled;
	byte unknown26[0xc4 - 0x26];
};

/* the actor as ai_find_actor_threatening_player reads it */
struct s_ai_conversation_actor
{
	byte unknown000[7];
	bool is_swarm;
	byte unknown008;
	bool is_awake;
	byte unknown00a[0x18 - 0xa];
	long unit_index;
	byte unknown01c[0x238 - 0x1c];
	point3f position;
	byte unknown244[0x338 - 0x244];
	long prop_index;
	byte unknown33c[0x6fe - 0x33c];
	short firing_state;
	byte unknown700[0x888 - 0x700];
};

struct s_ai_conversation_object
{
	long definition_index;
	byte unknown004[0x13c - 0x4];
	long player_index;
};

struct s_ai_conversation_unit_definition
{
	byte unknown00[0xbc];
	dword unknownbc_0 : 19;
	dword is_close_range_threat : 1;
	dword unknownbc_20 : 12;
};

/* What prop_view_get_from_node returns, as ai_find_actor_threatening_player reads it. time is when the
   actor last saw the prop. */
struct s_ai_conversation_view
{
	byte unknown00[0x10];
	long time;
};

/* the character's settings for a weapon (actor_get_character_weapon_settings);
   ai_find_actor_threatening_player uses the range only with flag 4 */
struct s_ai_weapon_properties
{
	byte flags;
	byte unknown01[0xc - 0x1];
	real range;
};

struct s_prop_node;
struct s_prop_tracking_view;
s_prop_tracking_view *prop_view_get_from_node(s_prop_node *node);
long actor_find_active_weapon(long actor_index);
point3f *object_get_world_position(long object_index, point3f *result);

static __forceinline long real_to_long(real value);

/* the game ticks in a number of seconds, rounded */
static inline long ai_seconds_to_ticks(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}
void *actor_get_character_weapon_settings(long actor_index, long key);

static inline s_ai_conversation_object *ai_conversation_object_get(long object_index)
{
	return (s_ai_conversation_object *)((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

long character_general_settings_get(long index);
void __stdcall swarm_request_effect_spawn(long tag_index, long ticks, long object_index, long node_index, real lower, real upper,
	transform4x3f const *matrix);

/* Forwards an effect's request to spawn creatures if the AI is active and tag_index defines a swarm. */
// @retail 0x1ca290
void ai_spawn_swarm_from_effect(long tag_index, long ticks, long object_index, long node_index, real lower, real upper, transform4x3f const *matrix)
{
	if (g_ai_shared_state->active && (*(byte *)character_general_settings_get(tag_index) & 1))
	{
		swarm_request_effect_spawn(tag_index, ticks, object_index, node_index, lower, upper, matrix);
	}
}

/* the next record of the iterator's pool; false at the end */
static inline bool data_datum_iterator_next_inlined(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_next_absolute_index_inlined(data, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)datum << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		datum = 0;
	}
	iterator->datum = datum;
	return datum != 0;
}

// Returns the first awake actor that threatens a player, or -1. The initial filters use the stored
// prop distance. The threat tests then use the player's current world position.
// @retail 0x1ca2d0
long ai_find_actor_threatening_player(bool unknown)
{
	long game_time = g_game_time_globals->game_time;
	s_data_datum_iterator iterator;

	iterator.data = g_prop_references;
	iterator.datum_index = NONE;
	iterator.index = NONE;
	while (data_datum_iterator_next_inlined(&iterator))
	{
		s_prop_node_view *node = (s_prop_node_view *)iterator.datum;
		s_ai_prop_target *target;
		long actor_index;
		s_ai_conversation_actor *actor;
		bool ignore;
		s_ai_conversation_view *view;
		point3f position;
		real distance;
		real range;

		target = &((s_ai_prop_target *)g_props->data)[node->prop_index & 0xffff];
		if (!target->is_player_controlled || !target->is_hostile ||
			ai_conversation_object_get(target->object_index)->player_index == NONE)
		{
			continue;
		}
		actor_index = node->actor_index;
		actor = &((s_ai_conversation_actor *)g_actors->data)[actor_index & 0xffff];
		ignore = false;
		if (!actor->is_awake)
		{
			ignore = true;
		}
		// A unit with is_close_range_threat counts only at a stored distance of 4 or less.
		// For respawn checks (unknown set), beyond 15 the actor must target this player
		// and have a nonzero firing_state.
		if (!actor->is_swarm &&
			TEST_FIELD_BIT(((s_ai_conversation_unit_definition *)g_tag_instances[ai_conversation_object_get(actor->unit_index)->definition_index & 0xffff].bytes)->is_close_range_threat) &&
			node->distance > 4.0f)
		{
			ignore = true;
		}
		if (unknown && node->distance > 15.0f && (actor->firing_state == 0 || actor->prop_index != iterator.datum_index))
		{
			continue;
		}
		if (ignore)
		{
			continue;
		}
		view = (s_ai_conversation_view *)prop_view_get_from_node((s_prop_node *)node);
		object_get_world_position(node->object_index, &position);
		distance = (real)sqrt((position.z - actor->position.z) * (position.z - actor->position.z) +
			(position.y - actor->position.y) * (position.y - actor->position.y) +
			(position.x - actor->position.x) * (position.x - actor->position.x));
		// Outside states 1 and 2, a sighting less than 3 seconds ago counts at distances below 12.
		// Below 4, any state counts. The remaining tests require the player to be the current target.
		if (view && !(node->state >= 1 && node->state <= 2) && view->time != NONE &&
			game_time - view->time < ai_seconds_to_ticks(3.0f) && 12.0f > distance)
		{
			return actor_index;
		}
		if (4.0f > distance)
		{
			return actor_index;
		}
		if (actor->prop_index != iterator.datum_index)
		{
			continue;
		}
		// States 1 and 2 use a range of 15, extended to the weapon range plus 5 if flag 4 allows it.
		// States 3 and above use a distance below 12 and a time difference under 5 seconds.
		range = 15.0f;
		{
			long weapon_index = actor_find_active_weapon(actor_index);

			if (weapon_index != NONE)
			{
				s_ai_weapon_properties *properties = (s_ai_weapon_properties *)actor_get_character_weapon_settings(actor_index, ai_conversation_object_get(weapon_index)->definition_index);

				if (properties && (properties->flags & 4))
				{
					real weapon_range = properties->range + 5.0f;

					if (!(15.0f > weapon_range))
					{
						range = weapon_range;
					}
				}
			}
		}
		if (node->state >= 1 && node->state <= 2 && range > distance)
		{
			return actor_index;
		}
		if (node->state >= 3)
		{
			view = (s_ai_conversation_view *)prop_view_get_from_node((s_prop_node *)node);
			if (view && 12.0f > distance && game_time - view->time < ai_seconds_to_ticks(5.0f))
			{
				return actor_index;
			}
		}
	}
	return NONE;
}

// If an enemy blocks a checkpoint, writes its unit index and returns true.
// @retail 0x1ca630
bool ai_has_checkpoint_threat(long *unit_index)
{
	long actor_index = ai_find_actor_threatening_player(false);

	if (actor_index != NONE)
	{
		*unit_index = ((s_ai_conversation_actor *)g_actors->data)[actor_index & 0xffff].unit_index;
		return true;
	}
	return false;
}

// Tells whether an enemy threatens a player, so that the other player cannot respawn there in a cooperative
// game.
// @retail 0x1ca670
bool ai_is_respawn_blocked(void)
{
	return ai_find_actor_threatening_player(true) != NONE;
}

void actor_on_projectile_impact(long object_index, long target_index);

#pragma optimize("gy", off)
// Lets the firing actor track shots that fall short of its target.
// @retail 0x1ca9f0
void __stdcall ai_on_projectile_impact(long object_index, long target_index)
{
	if (g_ai_shared_state->active)
		actor_on_projectile_impact(object_index, target_index);
}
#pragma optimize("gy", on)

void hash_table_initialize(hash_table *table);
void squad_load_scenario_definitions(void);
void vocalization_queues_initialize_for_map(void);
void ai_assault_reset(void);
extern s_record_pool *g_swarms;
extern long g_ai_script_context_actor;
extern long g_ai_script_context_squad;

/* makes a pool valid and empty */
PRIVATE inline void ai_pool_reset(s_record_pool *pool)
{
	pool->valid = true;
	record_pool_release_all(pool);
}

// Starts the ai for a map with everything empty and the scenario's squads loaded. In multiplayer (state 2)
// it stays off.
// @retail 0x1c79e0
void ai_reset_map_state(void)
{
	if (g_current_game_options->state == 2)
		g_ai_shared_state->active = false;
	else
	{
		ai_globals_initialize_for_new_map();
		ai_pool_reset(g_actors);
		hash_table_initialize((hash_table *)g_firing_position_owners);
		ai_pool_reset(g_swarms);
		ai_pool_reset(g_props);
		ai_pool_reset(g_prop_references);
		ai_pool_reset(g_prop_trackings);
		squad_load_scenario_definitions();
		memset(g_ai_trigger_latched_flags, 0, 0x20);
		ai_pool_reset(g_clumps);
		ai_pool_reset(g_joint_states);
		ai_pool_reset(g_ai_dynamic_firing_points);
		ai_pool_reset(g_command_scripts);
		ai_pool_reset(g_joint_command_scripts);
		g_ai_script_context_actor = NONE;
		g_ai_script_context_squad = NONE;
		vocalization_queues_initialize_for_map();
		memset(g_ai_scene_started_flags, 0, 0x10);
		ai_pool_reset(g_ai_flock_pool);
		ai_assault_reset();
		*(short *)((byte *)g_ai_shared_state + 0x3e) = 0;
		*(short *)((byte *)g_ai_shared_state + 0x3c) = 0;
		memset((byte *)g_ai_shared_state + 0x40, 0, 0x300);
		g_ai_shared_state->active = true;
	}
}

/* walks the players */
struct s_ai_player_iterator
{
	s_ai_player_datum *player;
	s_record_pool_iterator records;
};

/* walks the prop references of an actor */
struct s_actor_prop_iterator
{
	long index;
	long next;
};

PRIVATE __forceinline s_prop_node_view *actor_next_prop(s_actor_prop_iterator *iterator)
{
	s_prop_node_view *node = NULL;
	long index = iterator->next;
	if (index != NONE)
	{
		node = prop_node_get(index);
		iterator->index = index;
		iterator->next = node->next_index;
	}
	return node;
}

long actor_resolve_object_prop(long object_index, long actor_index, bool create);

// Counts and records other bipeds on foot in the actor's clump and nonhostile state 1 props on foot
// that are bipeds with body vitality left. Unless team 1 is an enemy, it also adds player bipeds
// outside the actor's vehicle, even beyond maximum_count.
// @retail 0x1c89b0
short __stdcall ai_collect_friendly_fire_capsules(long actor_index, short maximum_count, s_ai_capsule_view *capsules)
{
 s_actor_view *actor = actor_get(actor_index);
 long count = 0;
 if (actor->clump_object_index != NONE)
 {
  s_clump_member_iterator iterator;
  s_actor_view *other;
  iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
  iterator.index = NONE;
  while ((other = element_502420_member_next(&iterator)) != NULL)
  {
   if (iterator.index != actor_index && (short)count < maximum_count && other->unit_index != NONE && other->vehicle_index == NONE)
   {
    long object_index = other->unit_index;
    if (((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].type == 0)
     ai_build_biped_capsule(NONE, object_index, &capsules[(short)count++]);
   }
  }
 }
 s_actor_prop_iterator prop_iterator;
 s_prop_node_view *node;
 prop_iterator.next = actor_get(actor_index)->first_prop_index;
 while ((node = actor_next_prop(&prop_iterator)) != NULL)
 {
  s_prop_state_view *state = prop_node_state(node);
  s_ai_prop_target *target = &((s_ai_prop_target *)g_props->data)[node->prop_index & 0xffff];
  if (!target->is_hostile && !*((bool *)state + 0x5e) && node->state == 1 && state->vehicle_index == NONE)
  {
   long object_index = node->object_index;
   if (((1 << object_get(object_index)->type) & 1) && (short)count < maximum_count)
   {
    ai_build_biped_capsule(prop_iterator.index, object_index, &capsules[(short)count]);
    ++count;
   }
  }
 }
 if (!team_is_enemy(actor->team, 1))
 {
  s_ai_player_iterator iterator;
  iterator.records.data = g_player_records;
  iterator.records.index = NONE;
  s_ai_player_datum *player;
  while ((player = (s_ai_player_datum *)data_iterator_next_inlined(&iterator.records)) != NULL)
  {
   long object_index = player->unit_index;
   if (object_index == NONE)
    continue;
   s_ai_object_header *headers = (s_ai_object_header *)g_object_headers->data;
   s_ai_object_header *header = &headers[object_index & 0xffff];
   if (header->type != 0)
    continue;
   s_slot_object_view *object = (s_slot_object_view *)header->object;
   if (object->parent_index != NONE)
   {
    long parent = object->parent_index;
    long root = object_get_controlling_parent(parent);
    if (headers[root & 0xffff].type == 1)
     parent = root;
    if (parent == actor->vehicle_index)
     continue;
   }
   long prop_index = actor_resolve_object_prop(object_index, actor_index, false);
   ai_build_biped_capsule(prop_index, player->unit_index, &capsules[(short)count]);
   ++count;
  }
 }
 return (short)count;
}

struct s_actor_creation_definition
{
    dword flags;
    short type;
};

struct s_actor_creation_tag
{
    byte unknown00[8];
    long parent_index;
    byte unknown0c[0x34 - 0xc];
    long count;
    dword *flags;
};

bool actor_behavior_start_at_level(long index, short type, s_slot *data, short slot);

// Creates an actor of a character with all its fields at their start values and its first behavior running
// (0x72 for a swarm, 1 for others). Returns its index, or -1. If the character, or else its nearest parent
// with settings, may take part in the group assault, the actor is counted for it.
// @retail 0x1dfb90
long __stdcall actor_create(long definition_index)
{
	long const *definition_reference = &definition_index;
	long result = NONE;
	if (*definition_reference != NONE)
	{
		s_record_pool *pool = g_actors;
		result = record_pool_allocate(pool);
		if (result != NONE)
		{
			long actor_offset = (result & 0xffff) * 0x888;
			byte *actor = pool->data + actor_offset;
			s_actor_creation_definition *definition = (s_actor_creation_definition *)character_general_settings_get(*definition_reference);
			*(long *)(actor + 0x54) = *definition_reference;
			dword is_swarm = definition->flags & 1;
			*(bool *)(actor + 7) = (bool)is_swarm;
			*(short *)(actor + 4) = definition->type;
			*(long *)(actor + 0x18) = NONE;
			*(long *)(actor + 0x1c) = NONE;
			*(long *)(actor + 0x30) = NONE;
			*(long *)(actor + 0x28) = NONE;
			*(long *)(actor + 0x34) = NONE;
			*(short *)(actor + 0x2c) = NONE;
			*(byte *)(actor + 0x8) = 1;
			*(long *)(actor + 0x10) = NONE;
			*(long *)(actor + 0x14) = NONE;
			*(byte *)(actor + 0xa) = 0;
			*(byte *)(actor + 0x3c) = 0;
			*(byte *)(actor + 0x9) = 0;
			*(byte *)(actor + 0xc) = 0;
			*(long *)(actor + 0x4c) = g_game_time_globals->game_time;
			*(short *)(actor + 0x42) = 0;
			*(short *)(actor + 0x46) = 0;
			*(long *)(actor + 0x58) = NONE;
			for (long i = 0; i < 16; ++i)
				((short *)((s_actor_view *)actor)->tracked_prop_indices)[i] = NONE;
			*(short *)(actor + 0x3e) = g_scenario_loaded_structure;
			*(long *)(actor + 0x7c) = NONE;
			*(long *)(actor + 0x32c) = NONE;
			*(s_reference *)(actor + 0x418) = g_firing_position_none;
			*(byte *)(actor + 0x3f2) = 0;
			*(long *)(actor + 0x3f4) = NONE;
			*(long *)(actor + 0x3f8) = NONE;
			*(short *)(actor + 0x3fc) = NONE;
			s_actor_view *actor_view = (s_actor_view *)(pool->data + actor_offset);
			actor_view->position_history_index = 3;
			long remaining = 4;
			s_reference *entry_reference = &actor_view->firing_position_history[0].reference;
			do
			{
				*entry_reference = g_firing_position_none;
				entry_reference = (s_reference *)((byte *)entry_reference + sizeof(actor_view->firing_position_history[0]));
			}
			while (--remaining);
			*(short *)(actor + 0x84) = 3;
			*(short *)(actor + 0x86) = 1;
			*(long *)(actor + 0x88) = 0;
			*(byte *)(actor + 0x220) = 0;
			*(byte *)(actor + 0x221) = 0;
			*(bool *)(actor + 0x229) = (bool)((definition->flags >> 1) & 1);
			*(byte *)(actor + 0x227) = 0;
			*(byte *)(actor + 0x228) = 0;
			*(byte *)(actor + 0x222) = 0;
			*(byte *)(actor + 0x22a) = 0;
			*(byte *)(actor + 0x223) = 0;
			*(byte *)(actor + 0x225) = 0;
			*(byte *)(actor + 0x226) = 0;
			*(byte *)(actor + 0x224) = 0;
			// The four behavior slots are cleared, and -1 marks them as unused.
			memset(actor + 0x90, 0, 0x100);
			long slot_index = 0;
			do
			{
				*(short *)(actor + 0x90 + slot_index * 0x40) = NONE;
				*(long *)(actor + 0x98 + slot_index * 0x40) = NONE;
				++slot_index;
			}
			while (slot_index < 4);
			*(short *)(actor + 0x190) = NONE;
			if (!*(bool *)(actor + 7))
				actor_behavior_start_at_level(result, 1, NULL, 0);
			else
				actor_behavior_start_at_level(result, 0x72, NULL, 0);
			for (long i = 0; i < 14; ++i)
				((long *)(actor + 0x1e8))[i] = NONE;
			long memory_index = 0;
			do
			{
				*(short *)(actor + 0x1c4 + memory_index * 0xc) = NONE;
				++memory_index;
			}
			while (memory_index < 3);
			memory_index = 0;
			do
			{
				*(short *)(actor + 0x194 + memory_index * 0xc) = NONE;
				++memory_index;
			}
			while (memory_index < 4);
			*(long *)(actor + 0x858) = NONE;
			*(long *)(actor + 0x85c) = NONE;
			*(long *)(actor + 0x28c) = NONE;
			*(long *)(actor + 0x26c) = NONE;
			*(long *)(actor + 0x274) = NONE;
			*(byte *)(actor + 0x2e0) = 0;
			*(byte *)(actor + 0x266) = 0;
			*(byte *)(actor + 0x268) = 0;
			*(byte *)(actor + 0x267) = 0;
			*(short *)(actor + 0x270) = 0;
			memset(actor + 0x3d4, 0, 0x1c);
			s_record_pool *reset_pool = g_actors;
			*(long *)(actor + 0x3e8) = NONE;
			*(byte *)(actor + 0x3e4) = 0;
			byte *reset_actor_storage = reset_pool->data;
			s_actor_view *reset_actor = (s_actor_view *)(reset_actor_storage + *(long const volatile *)&actor_offset);
			reset_actor->has_valid_path = false;
			reset_actor->blocking_object_index = NONE;
			reset_actor->obstacle_action = NONE;
			reset_actor->path_exclusion_mask = 0;
			reset_actor->saved_link_count = 0;
			reset_actor->goal_type = 0;
			reset_actor->route_status = 0;
			*(short *)(actor + 0x6fe) = 1;
			*(byte *)(actor + 0x714) = 1;
			*(byte *)(actor + 0x5d0) = 0;
			*(byte *)(actor + 0x5d1) = 0;
			*(long *)(actor + 0x634) = NONE;
			*(short *)(actor + 0x6fc) = 0;
			*(short *)(actor + 0x700) = 0;
			*(long *)(actor + 0x718) = NONE;
			*(real *)(actor + 0x71c) = 0.0f;
			*(short *)(actor + 0x720) = 0;
			*(short *)(actor + 0x702) = 0;
			*(short *)(actor + 0x704) = 0;
			*(short *)(actor + 0x706) = 0;
			*(long *)(actor + 0x734) = 0;
			*(long *)(actor + 0x724) = NONE;
			*(short *)(actor + 0x7c4) = 0;
			*(long *)(actor + 0x7c8) = NONE;
			*(long *)(actor + 0x7e0) = NONE;
			*(byte *)(actor + 0x7cc) = 0;
			*(real *)(actor + 0x7ac) = 0.0f;
			*(real *)(actor + 0x710) = 1.0f;
			*(byte *)(actor + 0x6d0) = 0;
			*(short *)(actor + 0x686) = 0;
			*(byte *)(actor + 0x6c0) = 0;
			*(long *)(actor + 0x6c4) = NONE;
			*(vector3f *)(actor + 0x6e0) = *g_real_math_forward3d;
			*(vector3f *)(actor + 0x6d4) = *g_real_math_forward3d;
			*(vector3f *)(actor + 0x6ec) = *g_real_math_forward3d;
			*(byte *)(actor + 0x6f8) = 1;
			*(short *)(actor + 0x6fa) = 0;
			*(byte *)(actor + 0x605) = 0;
			*(short *)(actor + 0x61e) = 0;
			*(long *)(actor + 0x6c8) = 0;
			*(byte *)(actor + 0x6cc) = 0;
			memset(actor + 0x654, 0, 0x28);
			*(byte *)(actor + 0x5d8) = 0;
			*(short *)(actor + 0x5da) = 0;
			*(point3f *)(actor + 0x5dc) = *g_real_math_origin3d;
			*(long *)(actor + 0x7f8) = NONE;
			*(short *)(actor + 0x5e8) = 0;
			*(byte *)(actor + 0x604) = 0;
			*(long *)(actor + 0x338) = NONE;
			*(long *)(actor + 0x33c) = 0;
			*(byte *)(actor + 0x340) = 0;
			*(long *)(actor + 0x350) = NONE;
			*(long *)(actor + 0x344) = NONE;
			*(long *)(actor + 0x348) = NONE;
			*(byte *)(actor + 0x354) = 0;
			*(long *)(actor + 0x2e8) = NONE;
			*(short *)(actor + 0x2ec) = NONE;
			*(short *)(actor + 0x2ee) = NONE;
			*(byte *)(actor + 0x2f0) = 0;
			*(short *)(actor + 0x2f4) = g_game_time_globals->ticks_per_second * 10;
			*(short *)(actor + 0x2f2) = NONE;
			*(long *)(actor + 0x2f8) = 0;
			*(long *)(actor + 0x2fc) = NONE;
			*(long *)(actor + 0x300) = NONE;
			*(short *)(actor + 0x304) = 0;
			*(short *)(actor + 0x306) = 0;
			*(long *)(actor + 0x308) = NONE;
			*(byte *)(actor + 0x30c) = 0;
			*(short *)(actor + 0x30e) = 0;
			*(short *)(actor + 0x310) = NONE;
			*(real *)(actor + 0x318) = 0.0f;
			*(short *)(actor + 0x31c) = NONE;
			*(short *)(actor + 0x31e) = 0;
			*(short *)(actor + 0x320) = 0;
			dword *tag_flags = NULL;
			byte *lookup_actor_storage = g_actors->data;
			long tag_index = ((s_actor_view *)(lookup_actor_storage + *(long const volatile *)&actor_offset))->character_index;
			while (tag_index != NONE)
			{
				s_actor_creation_tag *tag =
					(s_actor_creation_tag *)
						g_tag_instances[tag_index & 0xffff].bytes;
				if (tag->count > 0)
				{
					tag_flags = tag->flags;
					break;
				}
				tag_index = tag->parent_index;
			}
			if (tag_flags)
			{
				byte &tag_flag = *(byte *)&definition_index;
				tag_flag = (byte)((*tag_flags >> 3) & 1);
				if (tag_flag)
					++*(short *)((byte *)g_ai_assault_state + 6);
			}
		}
	}
	return result;
}

long segments_are_within_radius(point3f const *a, vector3f const *u, point3f const *b, vector3f const *v, real radius);

// Tells whether a shot from origin along direction (its full length) would pass all friends.
// excluded_object does not count. blocking_index, if given, gets the prop reference of the friend in the
// way, or -1.
// @retail 0x1c8d20
bool ai_firing_line_is_clear(long actor_index, long excluded_object, point3f const *origin,
    vector3f const *direction, long *blocking_index)
{
    bool result = true;
    long blocker = NONE;
    s_ai_capsule_view capsules[32];
    short count = ai_collect_friendly_fire_capsules(actor_index, 32, capsules);
    for (short i = 0; i < count; i++)
    {
        if (capsules[i].object_index == excluded_object)
            continue;
        char intersects;
        if (capsules[i].active)
            intersects = segment_intersects_sphere(origin, direction, &capsules[i].center, capsules[i].radius);
        else
            intersects = (char)segments_are_within_radius(origin, direction,
                &capsules[i].center, (vector3f *)&capsules[i].axis_x, capsules[i].radius);
        if (intersects)
        {
            result = false;
            blocker = capsules[i].prop_ref_index;
            break;
        }
    }
    if (blocking_index)
        *blocking_index = blocker;
    return result;
}

bool game_has_team_alliance(short team_a, short team_b);
real __stdcall actor_score_target(long actor_index, long prop_index);

/* Updates team, hostility and alliance for each prop known to an active actor.
   Only props with a tracking view get a new target score. */
// @retail 0x1c9a00
void ai_refresh_prop_teams(void)
{
    s_actor_iterator iterator;
    actor_iterator_initialize(&iterator, true);
    s_actor_view *actor;
    while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
    {
        s_actor_prop_iterator prop_iterator;
        s_prop_node_view *node;
        prop_iterator.next = actor_get(iterator.actor_index)->first_prop_index;
        while ((node = actor_next_prop(&prop_iterator)) != NULL)
        {
            byte *object = (byte *)((s_ai_object_header *)g_object_headers->data)[node->object_index & 0xffff].object;
            s_ai_prop_target *target = &((s_ai_prop_target *)g_props->data)[node->prop_index & 0xffff];
            s_prop_view_fields *view = prop_node_view(node);
            *(short *)((byte *)target + 0x20) = *(short *)(object + 0x138);
            target->is_hostile = game_is_team_hostile(actor->team, *(short *)((byte *)target + 0x20));
            target->is_allied = game_has_team_alliance(actor->team, *(short *)((byte *)target + 0x20));
            if (view)
                view->target_score = actor_score_target(iterator.actor_index, prop_iterator.index);
        }
    }
}
