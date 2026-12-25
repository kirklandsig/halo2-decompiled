// @flags /O2 /Ob1 /arch:SSE /Gr
/* The ai's shared state, its start and end for a map, its records of the players and the creation of
   actors. Also what the rest of the game asks of the ai: who is behind some damage, whether a friend is in
   the line of fire, whether an enemy is too near for a checkpoint, and which actors and squads to give up
   when memory is short. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "squads.h"
#include "actor_datum.h"
#include "unit_record.h"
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

#include "bipeds.h"
#include "record_pool.h"
#include "object_queries.h"
#include "actor_lifecycle.h"
#include "game_allegiances.h"
#include "actor_props.h"
#include "vocalization_selection.h"
#include "firing_position_scoring.h"
#include "swarm.h"
#include "squad_management.h"
#include "command_scripts.h"
#include "vocalization_queue.h"
#include "ai_direction_tables.h"
#include "aim_assist_and_behavior_choice.h"
#include "flock_cleanup.h"
#include "unit_requests.h"
#include "havok_memory_pools.h"
#include "array_sort.h"
#include "unit_eye_position.h"
#include "unit_object_type.h"
#include "actor_unit_management.h"
#include "simulation_entity_create.h"
#include "x87_round.h"
#include "character_tag_accessors.h"
#include "swarm_spawn_request.h"
#include "fixed_hash_table.h"
#include "ai_assault_and_references.h"
#include "ai_object_iterators.h"
#include "actor_behavior.h"
#include "quaternion_and_segment_math.h"
#include "actor_threat_assessment.h"
#include "game_loop.h"
#include "props.h"
#include "ai_team_sides.h"

#if GAME_BUILD
s_ai_player_records g_ai_player_records;
s_ai_player *g_extra_ai_player_records;
#else
s_ai_player *g_ai_player_records;
#endif

#include "ai_projectile_clearance.h"

enum e_dialogue_threat_level
{
	_dialogue_threat_none = 0,
	_dialogue_threat_facing_enemy,
	_dialogue_threat_off_axis_fire,
	_dialogue_threat_aimed_fire,
	_dialogue_threat_point_blank,
	_dialogue_threat_recent_hit,
	_dialogue_threat_heavy_shield_damage,
	_dialogue_threat_light_body_damage,
	_dialogue_threat_heavy_body_damage
};

enum e_ai_importance_kind
{
	_ai_importance_kind_squad = 0,
	_ai_importance_kind_actor = 1
};

enum e_actor_firing_state
{
	_actor_firing_state_idle = 0
};

enum
{
	k_maximum_actors = 0x100,
	k_path_node_bindings_size = 0x640,
	k_firing_position_owner_buckets = 0x400,
	k_ai_trigger_latched_flags_size = 0x20,
	k_maximum_clumps = 20,
	k_maximum_joint_states = 20,
	k_maximum_dynamic_firing_points = 15,
	k_dynamic_firing_point_set_size = 0x484,
	k_ai_scene_started_flags_size = 0x10,
	k_maximum_flocks = 10,
	k_flock_record_size = 0x28,
	k_ai_assault_state_size = 0x24,
	k_ai_projectile_event_buffer_size = 0x300,
	k_maximum_friendly_fire_capsules = 32
};

#define k_friendly_fire_capsule_margin 0.15f
#define k_damage_actor_scale_flag 8
#define k_character_swarm_flag 1
#define k_weapon_extends_threat_range_flag 4
#define k_close_threat_distance 4.0f
#define k_unseen_threat_distance 12.0f
#define k_default_threat_distance 15.0f
#define k_weapon_threat_range_margin 5.0f
#define k_unseen_threat_sighting_seconds 3.0f
#define k_target_threat_sighting_seconds 5.0f

// Adds 0.15 units to the biped's collision radius and records its prop reference, or NONE.
// @retail 0x1c8940
inline void ai_build_biped_capsule(long prop_ref_index, long object_index, s_ai_capsule_view *capsule)
{
	real height;
	real radius;
	biped_get_collision_capsule(object_index, &capsule->center, &height, &radius);
	capsule->is_sphere = height == 0.0f ? 1 : 0;
	vector3f_assign((vector3f *)&capsule->axis_x, 0.0f, 0.0f, height);
	capsule->radius = radius + k_friendly_fire_capsule_margin;
	capsule->prop_ref_index = prop_ref_index;
	capsule->object_index = object_index;
}

// @retail 0x1c7fe0
inline void ai_players_reset(void)
{
	long i;

#if GAME_BUILD // all there is, as a third player may be added after this
	for (i = 0; i < MAXIMUM_CAMPAIGN_PLAYERS; i++)
#else
	for (i = 0; i < MAXIMUM_AI_PLAYERS; i++)
#endif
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

// Gives a player a free record in the AI. Only runs in campaign.
// @retail 0x1c80f0
void ai_player_add(long player_index)
{
	if (g_current_game->game_type == _game_state_campaign)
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

// Returns the slot index in g_ai_player_records for player_index, or NONE.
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

// Returns the AI record for player_index, or NULL if none exists.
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
// Credits damage to the gunner if credit_gunner is set and a gunner is present. Otherwise it credits
// the driver or, without a driver, the unit itself. Returns NONE if the object is missing or is not a unit.
// @retail 0x1c9580
long ai_resolve_damage_source(long object_index, bool credit_gunner)
{
	long result = NONE;

	if (object_index != NONE)
	{
		s_ai_unit *unit = (s_ai_unit *)object_try_get(object_index, k_object_unit_mask);

		/* This makes the callers read object fields again afterwards, to match the original's code. */
		_ReadWriteBarrier();
		if (unit)
		{
			if (credit_gunner && unit->gunner_index != NONE)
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
real ai_get_threat_threshold(short threat_level)
{
	s_tag_header_globals *globals = g_globals_tag;
	real result = 0.0f;

	if (globals && globals->ai_globals_count > 0)
	{
		s_ai_globals_definition *definition = globals->ai_globals;

		switch (threat_level)
		{
		case _dialogue_threat_none:
			result = 0.0f;
			break;
		case _dialogue_threat_facing_enemy:
			result = definition->facing_enemy_threat;
			break;
		case _dialogue_threat_off_axis_fire:
			result = definition->off_axis_fire_threat;
			break;
		case _dialogue_threat_aimed_fire:
			result = definition->aimed_fire_threat;
			break;
		case _dialogue_threat_point_blank:
			result = definition->point_blank_threat;
			break;
		case _dialogue_threat_recent_hit:
			result = definition->recent_hit_threat;
			break;
		case _dialogue_threat_heavy_shield_damage:
			result = definition->heavy_shield_damage_threat;
			break;
		case _dialogue_threat_light_body_damage:
			result = definition->light_body_damage_threat;
			break;
		case _dialogue_threat_heavy_body_damage:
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
	return 1.0f - (real)pow(1.0f - fraction, g_game_time_globals->seconds_per_tick);
}

// Returns the controlling parent if it is a vehicle, otherwise the original object.
// @retail 0x1caa10
long ai_resolve_vehicle_parent(long object_index)
{
	long parent_index = object_get_controlling_parent(object_index);

	if (((s_ai_object_header *)g_object_headers->data)[parent_index & 0xffff].type != _object_kind_vehicle)
	{
		parent_index = object_index;
	}
	return parent_index;
}

/* the damage that ai_scale_outgoing_damage scales when k_damage_actor_scale_flag is set */
struct s_ai_scale_source
{
	byte unknown00[4];
	byte flags;
};

// Applies a positive outgoing_damage_scale only when the source allows actor scaling. Returns whether it applied.
// @retail 0x1c8440
bool ai_scale_outgoing_damage(long actor_index, real *damage, s_ai_scale_source const *source)
{
	bool result = false;

	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);

		if ((source->flags & k_damage_actor_scale_flag) && actor->outgoing_damage_scale > 0.0f)
		{
			*damage *= actor->outgoing_damage_scale;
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

__declspec(noinline) hash_table *fixed_hash_table_allocate(char const *name, long data_size, long bucket_count,
	dword (__stdcall *hash_proc)(void const *), bool (__stdcall *compare_proc)(void const *, void const *),
	long maximum_count, c_data_allocator *allocator);

// Allocates the actors, the path node bindings and the hash table of the firing positions' owners.
// @retail 0x1dfae0
void actor_storage_initialize(void)
{
	g_actors = data_new_inlined("actor", k_maximum_actors, sizeof(s_actor_view), 0, g_game_state_allocator);
	g_path_node_bindings = (s_output_entry *)game_state_reserve_block(NULL, NULL, k_path_node_bindings_size);
	g_firing_position_owners = (s_firing_position_owner_table *)fixed_hash_table_allocate("actor firing-position owners", sizeof(long), k_firing_position_owner_buckets,
		(dword (__stdcall *)(void const *))firing_position_hash_owner_key,
		(bool (__stdcall *)(void const *, void const *))firing_position_is_same_key, k_maximum_actors, g_game_state_allocator);
}

// Allocates everything the AI keeps in the game state.
// @retail 0x1c7790
void ai_allocate_game_state(void)
{
	g_ai_shared_state = (s_ai_globals *)game_state_reserve_block("ai globals", NULL, sizeof(s_ai_globals));
#if GAME_BUILD
	enum { k_saved_memory_size = 0x3be000 }; // the processor's part of it (game_state_allocate_storage)
	g_ai_player_records.first_two = (s_ai_player *)game_state_reserve_block("ai players", NULL, 2 * sizeof(s_ai_player));
	g_extra_ai_player_records = (s_ai_player *)(game_state_globals.base_address + k_saved_memory_size) - 2;
#else
	g_ai_player_records = (s_ai_player *)game_state_reserve_block("ai players", NULL, MAXIMUM_AI_PLAYERS * sizeof(s_ai_player));
#endif
	ai_globals_clear();
	actor_storage_initialize();
	swarm_storage_initialize();
	prop_pools_initialize();
	squad_storage_initialize();
	g_ai_trigger_latched_flags = game_state_reserve_block("ai 5044cc", NULL, k_ai_trigger_latched_flags_size);
	g_clumps = data_new_inlined("clump", k_maximum_clumps, sizeof(s_clump), 0, g_game_state_allocator);
	g_joint_states = data_new_inlined("joint state", k_maximum_joint_states, sizeof(s_actor_joint_state), 0, g_game_state_allocator);
	g_ai_event_audible_source_cluster = NONE;
	g_ai_dynamic_firing_points = data_new_inlined("dynamic firing points", k_maximum_dynamic_firing_points, k_dynamic_firing_point_set_size, 0, g_game_state_allocator);
	command_script_pools_initialize();
	vocalization_queues_initialize();
	g_ai_scene_started_flags = game_state_reserve_block("ai 5044d0", NULL, k_ai_scene_started_flags_size);
	ai_initialize_direction_tables();
	actor_behavior_tables_initialize();
	g_ai_flock_pool = data_new_inlined("flocks", k_maximum_flocks, k_flock_record_size, 0, g_game_state_allocator);
	g_ai_assault_state = game_state_reserve_block("ai 5047f4", NULL, k_ai_assault_state_size);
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

/* If the player is seated on a vehicle or biped, requests immediate dismount for riders whose actors
   belong to a BSP other than bsp_index. */
// @retail 0x1c7e70
void ai_dismount_other_bsp_riders(long player_index, short value)
{
	s_ai_player_datum *player = &((s_ai_player_datum *)g_player_records->data)[player_index & 0xffff];

	if (player->unit_index != NONE && object_get(player->unit_index)->seat_index != NONE)
	{
		long parent_index = object_get_root(player->unit_index);

		if (parent_index != NONE && ((1 << object_get(parent_index)->type) & k_object_unit_mask))
		{
			s_object_child_iterator iterator;

			unit_rider_iterator_begin(&iterator, parent_index);
			while (unit_rider_iterator_next(&iterator))
			{
				long actor_index = object_get(iterator.child_index)->actor_index;

				if (actor_index != NONE && ((s_ai_rider_actor *)actor_get(actor_index))->bsp_index != value)
				{
					unit_request_by_type(iterator.child_index, _unit_request_vehicle_exit_immediate);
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

/* An entry of ai_importance_list_build's list: an actor or a squad. importance is a game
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

/* the actor (g_actors) and the squad (g_squads) as the list reads them; k_squad_active_flag in the squad's
   flags is set while it is active */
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

// Sorts older times first and, for equal times, actors before squads. True means that first goes after second.
// @retail 0x1c86d0
bool __stdcall ai_importance_compare(void const *first, void const *second, void const *context)
{
	s_ai_importance_entry const *first_entry = (s_ai_importance_entry const *)first;
	s_ai_importance_entry const *second_entry = (s_ai_importance_entry const *)second;
	long first_importance = first_entry->importance;
	long second_importance = second_entry->importance;
	bool result;

	if (second_importance < first_importance)
	{
		return true;
	}
	if (second_importance > first_importance)
	{
		return false;
	}
	result = first_entry->kind < second_entry->kind;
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
		actor = (s_ai_importance_actor *)(g_actors->data + (iterator->next_index & 0xffff) * (long)sizeof(s_actor_view));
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
			iterator->records.datum_index = (((s_squad_datum *)squad)->identifier << 16) | index;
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
void __stdcall ai_importance_list_build(long level, s_ai_importance_list *list, long size)
{
	s_ai_importance_actor_iterator actors;
	s_ai_importance_actor *actor;
	s_ai_importance_squad_iterator squads;

	list->count = 0;
	list->next_entry_index = 0;
	ai_importance_actor_iterator_new(&actors);
	while ((actor = ai_importance_actor_iterator_next(&actors)) != NULL && list->count < NUMBEROF(list->entries))
	{
		if (!actor->is_awake && actor->importance != NONE)
		{
			list->entries[list->count].kind = _ai_importance_kind_actor;
			list->entries[list->count].index = actors.index;
			list->entries[list->count].importance = actor->importance;
			list->count++;
		}
	}
	ai_importance_squad_iterator_new(&squads);
	s_ai_importance_squad *squad;
	while ((squad = ai_importance_squad_iterator_next(&squads)) != NULL && list->count < NUMBEROF(list->entries))
	{
		if (!(squad->flags & k_squad_active_flag) && squad->unit_count > 0 && squad->importance != NONE)
		{
			list->entries[list->count].kind = _ai_importance_kind_squad;
			list->entries[list->count].index = squads.squad_index;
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

/* The point where the AI looks at an object: the body marker of a biped, vehicle or creature,
   the center of mass of a loose physics object, otherwise the center. */
// @retail 0x1caa40
void ai_object_get_position(long object_index, point3f *position)
{
	s_ai_position_object *object = (s_ai_position_object *)((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	long type_mask = 1 << object->type;

	if (type_mask & k_object_unit_mask)
	{
		unit_get_body_marker_position(object_index, position);
	}
	else if (type_mask & k_object_creature_flag)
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
	byte has_been_friendly;
	bool is_player_controlled;
	byte unknown26[0xc4 - 0x26];
};

/* the actor as ai_find_actor_threatening_player reads it */
struct s_ai_threat_actor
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
	long prop_ref_index;
	byte unknown33c[0x6fe - 0x33c];
	short firing_state;
	byte unknown700[0x888 - 0x700];
};

struct s_ai_threat_object
{
	long definition_index;
	byte unknown004[0x13c - 0x4];
	long player_index;
};

struct s_ai_threat_unit_definition
{
	byte unknown00[0xbc];
	dword unknownbc_0 : 19;
	dword is_close_range_threat : 1;
	dword unknownbc_20 : 12;
};

/* What prop_view_get_from_node returns, as ai_find_actor_threatening_player reads it. time is when the
   actor last saw the prop. */
struct s_ai_threat_tracking_view
{
	byte unknown00[0x10];
	long time;
};

/* the character's settings for a weapon (actor_get_character_weapon_settings);
   ai_find_actor_threatening_player uses the range only when k_weapon_extends_threat_range_flag is set */
struct s_ai_weapon_properties
{
	byte flags;
	byte unknown01[0xc - 0x1];
	real range;
};

/* the game ticks in a number of seconds, rounded */
static inline long ai_seconds_to_ticks(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

static inline s_ai_threat_object *ai_threat_object_get(long object_index)
{
	return (s_ai_threat_object *)((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Forwards an effect's request to spawn creatures if the AI is active and character_index defines a swarm. */
// @retail 0x1ca290
void ai_spawn_swarm_from_effect(long character_index, long delay_ticks, long source_object_index, long node_index, real minimum_speed, real maximum_speed, transform4x3f const *matrix)
{
	if (g_ai_shared_state->active && (*(byte *)character_general_settings_get(character_index) & k_character_swarm_flag))
	{
		swarm_request_effect_spawn(character_index, delay_ticks, source_object_index, node_index, minimum_speed, maximum_speed, matrix);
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

// Returns the first awake actor that threatens a player, or NONE. The initial filters use the stored
// prop distance. The threat tests then use the player's current world position.
// @retail 0x1ca2d0
long ai_find_actor_threatening_player(bool is_respawn_check)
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
		s_ai_threat_actor *actor;
		bool ignore;
		s_ai_threat_tracking_view *view;
		point3f position;
		real distance;
		real range;

		target = &((s_ai_prop_target *)g_props->data)[node->prop_index & 0xffff];
		if (!target->is_player_controlled || !target->is_hostile ||
			ai_threat_object_get(target->object_index)->player_index == NONE)
		{
			continue;
		}
		actor_index = node->actor_index;
		actor = &((s_ai_threat_actor *)g_actors->data)[actor_index & 0xffff];
		ignore = false;
		if (!actor->is_awake)
		{
			ignore = true;
		}
		// A unit with is_close_range_threat counts only at a stored distance of 4 or less.
		// For respawn checks, beyond 15 the actor must target this player
		// and have a nonzero firing_state.
		if (!actor->is_swarm &&
			TEST_FIELD_BIT(((s_ai_threat_unit_definition *)g_tag_instances[ai_threat_object_get(actor->unit_index)->definition_index & 0xffff].bytes)->is_close_range_threat) &&
			node->distance > k_close_threat_distance)
		{
			ignore = true;
		}
		if (is_respawn_check && node->distance > k_default_threat_distance && (actor->firing_state == _actor_firing_state_idle || actor->prop_ref_index != iterator.datum_index))
		{
			continue;
		}
		if (ignore)
		{
			continue;
		}
		view = (s_ai_threat_tracking_view *)prop_view_get_from_node((s_prop_node *)node);
		object_get_world_position(node->object_index, &position);
		distance = (real)sqrt((position.z - actor->position.z) * (position.z - actor->position.z) +
			(position.y - actor->position.y) * (position.y - actor->position.y) +
			(position.x - actor->position.x) * (position.x - actor->position.x));
		// Outside states 1 and 2, a sighting less than 3 seconds ago counts at distances below 12.
		// Below 4, any state counts. The remaining tests require the player to be the current target.
		if (view && !(node->state >= _prop_perceived && node->state <= _prop_just_lost) && view->time != NONE &&
			game_time - view->time < ai_seconds_to_ticks(k_unseen_threat_sighting_seconds) && k_unseen_threat_distance > distance)
		{
			return actor_index;
		}
		if (k_close_threat_distance > distance)
		{
			return actor_index;
		}
		if (actor->prop_ref_index != iterator.datum_index)
		{
			continue;
		}
		// States 1 and 2 use a range of 15, extended to the weapon range plus 5 if flag 4 allows it.
		// States 3 and above use a distance below 12 and a time difference under 5 seconds.
		range = k_default_threat_distance;
		{
			long weapon_index = actor_find_active_weapon(actor_index);

			if (weapon_index != NONE)
			{
				s_ai_weapon_properties *properties = (s_ai_weapon_properties *)actor_get_character_weapon_settings(actor_index, ai_threat_object_get(weapon_index)->definition_index);

				if (properties && (properties->flags & k_weapon_extends_threat_range_flag))
				{
					real weapon_range = properties->range + k_weapon_threat_range_margin;

					if (!(k_default_threat_distance > weapon_range))
					{
						range = weapon_range;
					}
				}
			}
		}
		if (node->state >= _prop_perceived && node->state <= _prop_just_lost && range > distance)
		{
			return actor_index;
		}
		if (node->state >= _prop_remembered)
		{
			view = (s_ai_threat_tracking_view *)prop_view_get_from_node((s_prop_node *)node);
			if (view && k_unseen_threat_distance > distance && game_time - view->time < ai_seconds_to_ticks(k_target_threat_sighting_seconds))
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
		*unit_index = ((s_ai_threat_actor *)g_actors->data)[actor_index & 0xffff].unit_index;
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

#pragma optimize("gy", off)
// Lets the firing actor track shots that fall short of its target.
// @retail 0x1ca9f0
void __stdcall ai_on_projectile_impact(long projectile_index, long target_index)
{
	if (g_ai_shared_state->active)
		actor_on_projectile_impact(projectile_index, target_index);
}
#pragma optimize("gy", on)

/* makes a pool valid and empty */
PRIVATE inline void ai_pool_reset(s_record_pool *pool)
{
	pool->valid = true;
	record_pool_release_all(pool);
}

// Starts the AI for a map with everything empty and the scenario's squads loaded. In multiplayer
// it stays off.
// @retail 0x1c79e0
void ai_reset_map_state(void)
{
	if (g_current_game->game_type == _game_state_multiplayer)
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
		memset(g_ai_trigger_latched_flags, 0, k_ai_trigger_latched_flags_size);
		ai_pool_reset(g_clumps);
		ai_pool_reset(g_joint_states);
		ai_pool_reset(g_ai_dynamic_firing_points);
		ai_pool_reset(g_command_scripts);
		ai_pool_reset(g_joint_command_scripts);
		g_ai_script_context_actor = NONE;
		g_ai_script_context_squad = NONE;
		vocalization_queues_initialize_for_map();
		memset(g_ai_scene_started_flags, 0, k_ai_scene_started_flags_size);
		ai_pool_reset(g_ai_flock_pool);
		ai_assault_reset();
		*(short *)((byte *)g_ai_shared_state + 0x3e) = 0;
		*(short *)((byte *)g_ai_shared_state + 0x3c) = 0;
		memset((byte *)g_ai_shared_state + 0x40, 0, k_ai_projectile_event_buffer_size);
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

// Counts and records other bipeds on foot in the actor's clump and nonhostile perceived props on foot
// that are bipeds with body vitality left. Unless the player team is an enemy, it also adds player
// bipeds outside the actor's vehicle, even beyond maximum_count.
// @retail 0x1c89b0
short __stdcall ai_collect_friendly_fire_capsules(long actor_index, short maximum_count, s_ai_capsule_view *capsules)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;
	if (actor->clump_index != NONE)
	{
		s_clump_member_iterator iterator;
		s_actor_view *other;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = clump_next_member(&iterator)) != NULL)
		{
			if (iterator.index != actor_index && (short)count < maximum_count && other->unit_index != NONE && other->vehicle_index == NONE)
			{
				long object_index = other->unit_index;
				if (((s_ai_object_header *)g_object_headers->data)[object_index & 0xffff].type == _object_kind_biped)
					ai_build_biped_capsule(NONE, object_index, &capsules[(short)count++]);
			}
		}
	}
	s_actor_prop_iterator prop_iterator;
	s_prop_node_view *node;
	prop_iterator.next = actor_get(actor_index)->first_prop_ref_index;
	while ((node = actor_next_prop(&prop_iterator)) != NULL)
	{
		s_prop_state_view *state = prop_node_state(node);
		s_ai_prop_target *target = &((s_ai_prop_target *)g_props->data)[node->prop_index & 0xffff];
		if (!target->is_hostile && !((s_actor_object_observation *)state)->has_depleted_body && node->state == _prop_perceived && state->vehicle_index == NONE)
		{
			long object_index = node->object_index;
			if (((1 << object_get(object_index)->type) & k_object_biped_flag) && (short)count < maximum_count)
			{
				ai_build_biped_capsule(prop_iterator.index, object_index, &capsules[(short)count]);
				++count;
			}
		}
	}
	if (!team_is_enemy(actor->team, k_ai_player_team))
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
			if (header->type != _object_kind_biped)
				continue;
			s_slot_object_view *object = (s_slot_object_view *)header->object;
			if (object->parent_index != NONE)
			{
				long parent = object->parent_index;
				long root = object_get_controlling_parent(parent);
				if (headers[root & 0xffff].type == _object_kind_vehicle)
					parent = root;
				if (parent == actor->vehicle_index)
					continue;
			}
			long prop_ref_index = actor_resolve_object_prop(object_index, actor_index, false);
			ai_build_biped_capsule(prop_ref_index, player->unit_index, &capsules[(short)count]);
			++count;
		}
	}
	return (short)count;
}

struct s_actor_creation_tag
{
	byte unknown00[8];
	long parent_index;
	byte unknown0c[0x34 - 0xc];
	long count;
	dword *flags;
};

// Creates an actor of a character with all its fields at their start values and its first behavior running
// (0x72 for a swarm, 1 for others). Returns its index, or NONE. If the character, or else its nearest parent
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
			s_actor_view *actor = (s_actor_view *)(pool->data + actor_offset);
			s_actor_creation_definition *definition = (s_actor_creation_definition *)character_general_settings_get(*definition_reference);
			actor->character_index = *definition_reference;
			dword is_swarm = definition->flags & 1;
			actor->is_swarm = (bool)is_swarm;
			actor->behavior_class = definition->type;
			actor->unit_index = NONE;
			actor->swarm_index = NONE;
			actor->squad_index = NONE;
			actor->reassignment_squad_index = NONE;
			actor->previous_squad_index = NONE;
			actor->reassignment_ticks = NONE;
			actor->needs_reactivation = 1;
			actor->deactivation_time = NONE;
			actor->last_active_cluster_time = NONE;
			actor->unassigned_flag = 0;
			actor->awaiting_squad_flag = 0;
			actor->awake_flag = 0;
			actor->cleanup_flag = 0;
			actor->creation_time = g_game_time_globals->game_time;
			actor->path_update_ticks = 0;
			actor->tracking_update_ticks = 0;
			actor->first_prop_ref_index = NONE;
			for (long i = 0; i < 16; ++i)
				((short *)((s_actor_view *)actor)->tracked_prop_indices)[i] = NONE;
			actor->bsp_index = g_scenario_loaded_structure;
			actor->clump_index = NONE;
			actor->highest_threat_prop_ref_index = NONE;
			actor->claimed_firing_position = g_firing_position_none;
			actor->search_areas_flag = 0;
			actor->location_record_index = NONE;
			actor->location_record_owner_index = NONE;
			actor->location_record_update_count = NONE;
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
			actor->activity_mode = 3;
			actor->alert_state = 1;
			actor->alert_decay_ticks = 0;
			actor->searching_flag = 0;
			actor->share_sightings_flag = 0;
			actor->flying = (bool)((definition->flags >> 1) & 1);
			actor->reached_firing_position_flag = 0;
			actor->blind_flag = 0;
			actor->is_retreat_blocked = 0;
			actor->deployable_weapon_flag = 0;
			actor->close_approach_flag = 0;
			actor->pursuit_flag = 0;
			actor->pursuit_action_flag = 0;
			actor->avoids_vehicles = 0;
			// The four behavior slots are cleared, and -1 marks them as unused.
			memset(actor->slots, 0, 0x100);
			long slot_index = 0;
			do
			{
				actor->slots[slot_index].type = NONE;
				*(long *)((byte *)actor + 0x98 + slot_index * 0x40) = NONE;
				++slot_index;
			}
			while (slot_index < 4);
			actor->current = NONE;
			if (!actor->is_swarm)
				actor_behavior_start_at_level(result, 1, NULL, 0);
			else
				actor_behavior_start_at_level(result, 0x72, NULL, 0);
			for (long i = 0; i < 14; ++i)
				((long *)((byte *)actor + 0x1e8))[i] = NONE;
			long memory_index = 0;
			do
			{
				*(short *)((byte *)actor + 0x1c4 + memory_index * 0xc) = NONE;
				++memory_index;
			}
			while (memory_index < 3);
			memory_index = 0;
			do
			{
				*(short *)((byte *)actor + 0x194 + memory_index * 0xc) = NONE;
				++memory_index;
			}
			while (memory_index < 4);
			actor->first_command_script_index = NONE;
			actor->active_command_script_index = NONE;
			actor->path_location.sector_index = NONE;
			actor->vehicle_index = NONE;
			actor->weapon_holder_index = NONE;
			actor->has_cached_player_weight = 0;
			actor->is_driver = 0;
			actor->is_gunner = 0;
			actor->is_passenger = 0;
			actor->steering_mode = 0;
			memset((byte *)actor + 0x3d4, 0, 0x1c);
			s_record_pool *reset_pool = g_actors;
			actor->last_vehicle_charge_time = NONE;
			actor->can_cross_broken_surfaces[0] = 0;
			byte *reset_actor_storage = reset_pool->data;
			s_actor_view *reset_actor = (s_actor_view *)(reset_actor_storage + *(long const volatile *)&actor_offset);
			reset_actor->has_valid_path = false;
			reset_actor->blocking_object_index = NONE;
			reset_actor->obstacle_action = NONE;
			reset_actor->path_exclusion_mask = 0;
			reset_actor->saved_link_count = 0;
			reset_actor->goal_type = 0;
			reset_actor->route_status = 0;
			actor->firing_state = 1;
			actor->moved_during_burst_flag = 1;
			actor->moving_flag = 0;
			actor->movement_aiming_flag = 0;
			actor->perch_expiration_time = NONE;
			actor->weapon_flags = 0;
			actor->firing_state_ticks = 0;
			actor->burst_start_time = NONE;
			actor->burst_distance = 0.0f;
			actor->short_impact_count = 0;
			actor->firing_delay_ticks = 0;
			actor->shot_delay = 0;
			actor->blocked_ticks = 0;
			actor->target_ticks = 0;
			actor->target_prop_ref_index = NONE;
			actor->grenade_attempt_ticks = 0;
			actor->last_throw_time = NONE;
			actor->grenade_target_prop_ref_index = NONE;
			actor->tracks_target_flag = 0;
			actor->projectile_speed = 0.0f;
			actor->firing_pattern_blend_fraction = 1.0f;
			actor->is_weapon_lowered = 0;
			actor->override_ticks = 0;
			actor->can_play_idle_animation = 0;
			actor->idle_animation_timer = NONE;
			actor->aiming_direction = *g_real_math_forward3d;
			actor->reference_facing = *g_real_math_forward3d;
			actor->looking_direction = *g_real_math_forward3d;
			actor->aiming = 1;
			actor->unknown6fa = 0;
			actor->movement_override_flag = 0;
			actor->movement_pause_ticks = 0;
			actor->pending_animation = 0;
			actor->requires_facing_alignment_byte = 0;
			memset((byte *)actor + 0x654, 0, 0x28);
			actor->stuck_flag = 0;
			actor->stuck_ticks = 0;
			actor->stuck_reference_position = *g_real_math_origin3d;
			actor->unknown7f8 = NONE;
			actor->isolated_search_count = 0;
			actor->turning_in_place_flag = 0;
			actor->prop_ref_index = NONE;
			actor->target_marker = 0;
			actor->target_marker_flag = 0;
			actor->low_threat_ticks = NONE;
			actor->threat_prop_ref_index = NONE;
			actor->sight_blocker_index = NONE;
			actor->reduce_target_bonus_flag = 0;
			actor->last_vehicle_index = NONE;
			actor->last_seat_index = NONE;
			actor->vehicle_memory_ticks = NONE;
			actor->overturned_flag = 0;
			actor->vehicle_exit_delay_ticks = g_game_time_globals->ticks_per_second * 10;
			actor->seat_reentry_delay_ticks = NONE;
			actor->vehicle_crouch_start_time = 0;
			actor->last_casualty_time = NONE;
			actor->transition_object_index = NONE;
			actor->transition_memory_ticks = 0;
			actor->combat_inactivity_ticks = 0;
			actor->last_damage_callout_time = NONE;
			actor->player_gaze_flag = 0;
			actor->player_gaze_ticks = 0;
			actor->watching_player_index = NONE;
			actor->damage_since_taunt = 0.0f;
			actor->attention_player_index = NONE;
			actor->player_attention_ticks = 0;
			actor->player_attention_loss_ticks = 0;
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

// Tells whether a shot from origin along direction (its full length) would pass all friends.
// excluded_object does not count. blocking_index, if given, gets the prop reference of the friend in the
// way, or NONE.
// @retail 0x1c8d20
bool ai_firing_line_is_clear(long actor_index, long excluded_object, point3f const *origin,
	vector3f const *direction, long *blocking_index)
{
	bool result = true;
	long blocker = NONE;
	s_ai_capsule_view capsules[k_maximum_friendly_fire_capsules];
	short count = ai_collect_friendly_fire_capsules(actor_index, k_maximum_friendly_fire_capsules, capsules);
	for (short i = 0; i < count; i++)
	{
		if (capsules[i].object_index == excluded_object)
			continue;
		char intersects;
		if (capsules[i].is_sphere)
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
		prop_iterator.next = actor_get(iterator.actor_index)->first_prop_ref_index;
		while ((node = actor_next_prop(&prop_iterator)) != NULL)
		{
			s_unit_record *object = (s_unit_record *)((s_ai_object_header *)g_object_headers->data)[node->object_index & 0xffff].object;
			s_ai_prop *target = &((s_ai_prop *)g_props->data)[node->prop_index & 0xffff];
			s_prop_view_fields *view = prop_node_view(node);
			target->team = object->team;
			target->is_hostile = game_is_team_hostile(actor->team, target->team);
			target->has_been_friendly = game_has_team_alliance(actor->team, target->team);
			if (view)
				view->target_score = actor_score_target(iterator.actor_index, prop_iterator.index);
		}
	}
}
