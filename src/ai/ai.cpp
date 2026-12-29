// @flags /O2 /Ob1 /arch:SSE /Gr
/* This file sets up the AI for a map, creates its actors and answers the rest of the game's
   questions about them. An actor is an AI character. It controls a unit (a biped or vehicle)
   or a swarm of creatures. Its character tag supplies behavior settings and can inherit them
   from a parent tag. Nearby teammates form a clump and share records of known objects or swarms
   called props.
   The AI also keeps a record for each campaign player. It handles damage, friendly fire, threats
   to checkpoints and respawns, and map cleanup. It borrows visibility buffers for searches and
   lists actors and squads the game can remove to free memory. Effects can request a swarm
   through ai_spawn_swarm_from_effect.
   Start at ai_allocate_game_state for storage, ai_reset_map_state for map setup
   and ai_dispose_from_old_map for cleanup. actor_create fills in a new actor.
   ai_find_actor_threatening_player holds back checkpoints and respawns.
   ai_firing_line_is_clear keeps actors from shooting friends. */

#include "ai.h"
#include "visible_clusters.h"
#include "damage.h"
#include "damage_event.h"
#include "ai_projectile_clearance.h"
#include "actor_movement.h"
#include "actor_movement_goals.h"
#include "dynamic_firing_points.h"
#include "actor_path_movement.h"
#include "actor_vehicle_turns.h"
#include "player_datum.h"
#include "layout_checks.h"
#include "object_kinds.h"
#include "object_tag_definitions.h"
#include "string_handles.h"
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
#include "ai_actor_traversal.h"
#include "unit_accessors.h"
#include <string.h>
#include <math.h>

#include "bipeds.h"
#include "record_pool.h"
#include "record_pool_slot.h"
#include "object_queries.h"
#include "actor_lifecycle.h"
#include "game_allegiances.h"
#include "actor_props.h"
#include "path_node_bindings.h"
#include "firing_position_scoring.h"
#include "swarm.h"
#include "squad_management.h"
#include "command_scripts.h"
#include "vocalization_queue.h"
#include "ai_direction_tables.h"
#include "actor_behavior_choice.h"
#include "flock_cleanup.h"
#include "scenario_flocks.h"
#include "unit_requests.h"
#include "physlib_memory_pools.h"
#include "array_sort.h"
#include "unit_eye_position.h"
#include "unit_object_type.h"
#include "actor_unit_management.h"
#include "simulation_entity_create.h"
#include "x87_round.h"
#include "character_tag_accessors.h"
#include "swarm_spawn_request.h"
#include "fixed_hash_table.h"
#include "ai_assault.h"
#include "ai_object_iterators.h"
#include "actor_behavior.h"
#include "quaternion_and_segment_math.h"
#include "actor_threat_assessment.h"
#include "props.h"
#include "ai_team_sides.h"
#include "bit_vector.h"
#include "port_differences.h"
#include "campaign_players.h"

AI_PLAYER_RECORDS g_ai_player_records;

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

enum
{
	k_path_node_bindings_size = k_path_node_binding_count * (long)sizeof(s_path_node_binding),
	k_firing_position_owner_buckets = 0x400,
	k_ai_trigger_latched_flags_size = 0x20,
	k_maximum_clumps = 20,
	k_maximum_joint_states = 20,
	k_maximum_dynamic_firing_sets = 15,
	k_ai_scene_started_flags_size = 0x10,
	k_maximum_flocks = 10,
	k_flock_record_size = (long)sizeof(s_flock),
	k_original_ai_player_slot_count = 2,
	k_actor_initial_vehicle_exit_seconds = 10,
	_character_flying_bit = 1
};

#define k_friendly_fire_capsule_margin 0.15f
#define k_character_swarm_flag 1
#define k_weapon_extends_threat_range_flag 4
#define k_close_threat_distance 4.0f
#define k_unseen_threat_distance 12.0f
#define k_default_threat_distance 15.0f
#define k_weapon_threat_range_margin 5.0f
#define k_unseen_threat_sighting_seconds 3.0f
#define k_target_threat_sighting_seconds 5.0f

// Builds a capsule around the biped for the friendly fire test. The capsule is a cylinder
// with rounded ends, or a sphere at zero height. Adds a safety margin to the radius
// and records the object index and the supplied prop reference, which can be NONE.
// @retail 0x1c8940
inline void ai_build_biped_capsule(long prop_ref_index, long object_index, s_ai_capsule_view *capsule)
{
	real height;
	real radius;
	biped_get_collision_capsule(object_index, &capsule->center, &height, &radius);
	capsule->is_sphere = height == 0.0f ? 1 : 0;
	vector3f_assign(&capsule->axis, 0.0f, 0.0f, height);
	capsule->radius = radius + k_friendly_fire_capsule_margin;
	capsule->prop_ref_index = prop_ref_index;
	capsule->object_index = object_index;
}

// Free all AI player slots and cancel seat reservations.
// @retail 0x1c7fe0
inline void ai_players_reset(void)
{
	long i;

	for (i = 0; i < MAXIMUM_CAMPAIGN_PLAYERS; i++) // the slots of players who may join later, too
	{
		g_ai_player_records[i].player_index = NONE;
		g_ai_player_records[i].reserved_vehicle_index = NONE;
		g_ai_player_records[i].seat_reservation_ticks = 0;
	}
}

// Clear the shared AI state and reset the player slots.
// @retail 0x1c7fa0
void ai_globals_clear(void)
{
	memset(g_ai_shared_state, 0, sizeof(s_ai_globals));
	ai_players_reset();
}

// Gives a campaign player the first free AI record, if any.
// @retail 0x1c80f0
void ai_player_add(long player_index)
{
	if (g_current_game->game_mode == _game_mode_campaign_level)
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
				player->reserved_vehicle_index = NONE;
				player->reserved_seat_index = NONE;
				player->seat_reservation_ticks = 0;
				added = true;
			}
		}
	}
}

// Enables AI, grenades and vocalizations and rebuilds campaign player records.
// The AI stays inactive until map setup finishes.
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
	globals->last_spawn_selection = NONE;
	globals->last_player_shot_time = NONE;
	globals->unused_index_pair_a.clear();
	globals->unused_index_pair_b.clear();
	globals->unused_index_pair_c.clear();
	ai_players_reset();
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		ai_player_add(iterator.datum_index);
	}
}

// Returns the slot index in g_ai_player_records for player_index, or NONE. Passing NONE finds a free slot.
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

// Returns the AI record for player_index, or NULL if none exists. Passing NONE finds a free record.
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

// Cancels seat reservations for the deleted object.
// @retail 0x1c8390
void ai_players_unit_deleted(long unit_index)
{
	long i = 0;

	do
	{
		s_ai_player *player = &g_ai_player_records[i];

		if (player->reserved_vehicle_index == unit_index)
		{
			player->reserved_vehicle_index = NONE;
			player->reserved_seat_index = NONE;
			player->seat_reservation_ticks = 0;
		}
		i++;
	}
	while (i < MAXIMUM_AI_PLAYERS);
}

// Passes a damage impulse to the unit's actor, if any, while the AI is active.
// shake is the strength of the impulse. The actor ignores it up to its character's threshold.
// @retail 0x1c9e10
void ai_on_unit_damage_impulse(long unit_index, real shake, vector3f const *direction)
{
	if (g_ai_shared_state->active)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		if (unit->actor_index != NONE)
			actor_record_impulse(unit->actor_index, direction, shake);
	}
}

/* Returns true if a player controls the unit and its team is not hostile to the actor's team.
   On success, notify asks the actor to yield its vehicle seat to the player. Refusal does not change the result. */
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
// Returns the index of the unit credited with the damage, or NONE if the object is missing or is not a unit.
// The gunner gets credit if credit_gunner is set and a gunner is present.
// Otherwise the driver gets credit, or the unit itself if it has no driver.
// @retail 0x1c9580
long ai_resolve_damage_source(long object_index, bool credit_gunner)
{
	long result = NONE;

	if (object_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);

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

/* Marks clusters (areas of the level) with awake actors and always returns true.
   Clears enough whole dwords for count bits. The mask stays empty while the AI is inactive. */
// @retail 0x1c9b50
bool ai_build_actor_cluster_mask(dword *mask, short count)
{
	memset(mask, 0, ((count + k_bit_vector_dword_mask) >> k_bit_vector_dword_shift) * sizeof(dword));
	if (g_ai_shared_state->active)
	{
		s_actor_iterator iterator;
		s_actor_view *actor;

		actor_iterator_initialize(&iterator, true);
		while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (actor->object_location.cluster_index >= 0 && actor->object_location.cluster_index < count)
			{
				mask[actor->object_location.cluster_index >> k_bit_vector_dword_shift] |=
					1 << (actor->object_location.cluster_index & k_bit_vector_dword_mask);
			}
		}
	}
	return true;
}

// Returns the minimum smoothed_threat an actor needs to speak a dialogue line of this threat level.
// threat_level is an e_dialogue_threat_level from the rule that selects the line.
// Returns zero for _dialogue_threat_none, an unknown level or missing settings.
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

// Returns the controlling vehicle's index, or the original index if no vehicle controls it.
// Supply a valid object whose chain of model variant children ends at a nonvariant child or root.
// @retail 0x1caa10
long ai_resolve_vehicle_parent(long object_index)
{
	long parent_index = object_get_controlling_parent(object_index);

	if (((s_object_header_datum *)g_object_headers->data)[
		parent_index & k_object_pool_index_mask].type != _object_kind_vehicle)
	{
		parent_index = object_index;
	}
	return parent_index;
}

CHECK_OFFSET(s_damage_event, flag_bytes, 4);

// Returns true if it multiplies the damage by the actor's outgoing_damage_scale.
// The scale must be positive and the low byte of the damage event flags must allow actor scaling.
// @retail 0x1c8440
bool ai_scale_outgoing_damage(long actor_index, real *damage, s_damage_event const *source)
{
	bool result = false;

	if (actor_index != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);

		if ((source->flag_bytes[0] & k_damage_scale_for_actor) && actor->outgoing_damage_scale > 0.0f)
		{
			*damage *= actor->outgoing_damage_scale;
			result = true;
		}
	}
	return result;
}

// AI pools and map state. A source cluster of NONE means no cached hearing mask.
s_record_pool *g_squad_groups;
s_record_pool *g_joint_command_scripts;
s_record_pool *g_ai_flock_pool;
void *g_ai_trigger_latched_flags;
void *g_ai_scene_started_flags;
s_ai_assault_state *g_ai_assault_state;
short g_ai_event_audible_source_cluster;

__declspec(noinline) hash_table *fixed_hash_table_allocate(char const *name, long data_size, long bucket_count,
	dword (__stdcall *hash_proc)(void const *), bool (__stdcall *compare_proc)(void const *, void const *),
	long maximum_count, c_data_allocator *allocator);

// Allocates the actor pool, path node bindings and hash table of firing position owners.
// @retail 0x1dfae0
void actor_storage_initialize(void)
{
	g_actors = data_new_inlined("actor", k_maximum_actors, sizeof(s_actor_view), 0, g_game_state_allocator);
	g_path_node_bindings = (s_path_node_binding *)game_state_reserve_block(NULL, NULL, k_path_node_bindings_size);
	g_firing_position_owners = (s_firing_position_owner_table *)fixed_hash_table_allocate(
		"actor firing-position owners", sizeof(long), k_firing_position_owner_buckets,
		(dword (__stdcall *)(void const *))firing_position_hash_owner_key,
		(bool (__stdcall *)(void const *, void const *))firing_position_is_same_key, k_maximum_actors, g_game_state_allocator);
}

// Allocates everything the AI keeps in the game state.
// The allocator ignores the names of the blocks, so "ai 5044cc" and the like have no meaning.
// @retail 0x1c7790
void ai_allocate_game_state(void)
{
	g_ai_shared_state = (s_ai_globals *)game_state_reserve_block("ai globals", NULL, sizeof(s_ai_globals));
	// The port reserves any extra players separately so the saved blocks keep their offsets.
	g_ai_player_records = (s_ai_player *)game_state_reserve_block("ai players", NULL,
		k_original_ai_player_slot_count * sizeof(s_ai_player));
	PORT_ONLY(campaign_reserve_extra_ai_players();)
	ai_globals_clear();
	actor_storage_initialize();
	swarm_storage_initialize();
	prop_pools_initialize();
	squad_storage_initialize();
	g_ai_trigger_latched_flags = game_state_reserve_block("ai 5044cc", NULL, k_ai_trigger_latched_flags_size);
	g_clumps = data_new_inlined("clump", k_maximum_clumps, sizeof(s_clump), 0, g_game_state_allocator);
	g_joint_states = data_new_inlined("joint state", k_maximum_joint_states,
		sizeof(s_actor_joint_state), 0, g_game_state_allocator);
	g_ai_event_audible_source_cluster = NONE;
	g_ai_dynamic_firing_points = data_new_inlined("dynamic firing points", k_maximum_dynamic_firing_sets,
		sizeof(s_dynamic_firing_set), 0, g_game_state_allocator);
	command_script_pools_initialize();
	vocalization_queues_initialize();
	g_ai_scene_started_flags = game_state_reserve_block("ai 5044d0", NULL, k_ai_scene_started_flags_size);
	ai_initialize_direction_tables();
	actor_behavior_tables_initialize();
	g_ai_flock_pool = data_new_inlined("flocks", k_maximum_flocks, k_flock_record_size, 0, g_game_state_allocator);
	g_ai_assault_state = (s_ai_assault_state *)game_state_reserve_block("ai 5047f4", NULL, sizeof(s_ai_assault_state));
}

// Shuts down active AI for the old map. It invalidates the pools, unlinks swarm creatures
// and requests deletion of flock members.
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

/* Asks riders on the player's mount to dismount immediately if their actors' level section
   (structure BSP) differs from bsp_index. The player must be seated and the root must be a vehicle
   or biped. Includes riders on units created by the mount's model variant. */
// @retail 0x1c7e70
void ai_dismount_other_bsp_riders(long player_index, short bsp_index)
{
	s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_record_pool_index_mask];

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

				if (actor_index != NONE && actor_get(actor_index)->bsp_index != bsp_index)
				{
					unit_request_by_type(iterator.child_index, _unit_request_vehicle_exit_immediate);
				}
			}
		}
	}
}

// Requests deletion of flock members and releases their flock records if the AI is active.
// @retail 0x1c7f60
void ai_clear_structure_flocks(void)
{
	if (g_ai_shared_state->active)
	{
		flock_dispose_from_old_bsp();
	}
}

// The AI borrows the camera and light query records as two scratch blocks.
// Each block is the size of one s_visible_cluster_collection (0x22974 bytes).
// If physics has a scratch pool, it gives up that pool and any physical overflow pool.
// Only the scratch pool is restored afterward.
struct s_ai_scratch_buffer
{
	bool used;
	byte padding_after_used[3];
	byte *address;
	long size;
};

CHECK_SIZE(s_ai_scratch_buffer, 0xc);

#define AI_SCRATCH_BUFFER_COUNT 2
#define AI_SCRATCH_BUFFER_SIZE ((long)sizeof(s_visible_cluster_collection))

s_ai_scratch_buffer g_ai_temporary_memory_blocks[AI_SCRATCH_BUFFER_COUNT];
bool g_ai_scratch_buffers_active;
long g_ai_scratch_physlib_pool_suspended;
byte *g_visibility_query_buffer;
bool g_visibility_query_buffer_borrowed;

// Returns whether the physics scratch pool must give up its memory while the AI borrows it.
inline bool ai_physlib_scratch_pool_exists(void)
{
	return g_physlib_scratch_pool != NULL;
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

		g_ai_scratch_physlib_pool_suspended = ai_physlib_scratch_pool_exists();
		if (g_ai_scratch_physlib_pool_suspended)
		{
			physlib_overflow_pools_dispose();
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

// Releases one AI scratch buffer. After the last release, visibility gets the memory back
// unless physics reclaims it for its scratch pool. The physical overflow pool stays released.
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
		if (g_ai_scratch_physlib_pool_suspended)
		{
			physlib_scratch_pool_initialize();
		}
	}
}


// Returns true if first belongs after second in the removal list.
// Older times come first. Actors precede squads when the times are equal.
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

// Starts a walk over actors outside squads using the unassigned list.
// Leaves the iterator untouched while AI is inactive.
PRIVATE inline void ai_importance_actor_iterator_new(s_squad_actor_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->squad_index = NONE;
		iterator->actor_index = NONE;
		iterator->next_actor_index = g_ai_shared_state->first_unassigned_actor_index;
	}
}

// Returns the next unassigned actor, or NULL at the end or while AI is inactive.
PRIVATE inline s_actor_view *ai_importance_actor_iterator_next(s_squad_actor_iterator *iterator)
{
	s_actor_view *actor = NULL;
	if (g_ai_shared_state->active && iterator->next_actor_index != NONE)
	{
		actor = (s_actor_view *)(g_actors->data +
			(iterator->next_actor_index & k_record_pool_index_mask) * (long)sizeof(s_actor_view));
		iterator->actor_index = iterator->next_actor_index;
		iterator->next_actor_index = actor->next_actor_index;
	}
	return actor;
}

// Starts a walk over the squad pool. Leaves the iterator untouched while the AI is inactive.
PRIVATE inline void ai_importance_squad_iterator_new(s_squad_pool_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->records.data = g_squads;
		iterator->records.index = NONE;
	}
}

// Returns the next squad, or NULL at the end or while the AI is inactive.
// squad_index gets the slot number alone, which is the low 16 bits of datum_index.
// The importance list stores this number. The high bits hold the salt, which distinguishes
// successive squads in the same slot.
PRIVATE __forceinline s_squad_datum *ai_importance_squad_iterator_next(s_squad_pool_iterator *iterator)
{
	s_squad_datum *squad = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *records = iterator->records.data;
		long index = data_find_index(records, iterator->records.index + 1);
		if (index != NONE)
		{
			squad = (s_squad_datum *)(records->data + records->size * index);
			iterator->records.index = index;
			iterator->records.datum_index = (squad->salt << k_record_pool_salt_shift) | index;
		}
		else
		{
			iterator->records.index = records->maximum_count;
			iterator->records.datum_index = NONE;
		}
		iterator->squad_index = iterator->records.datum_index & k_record_pool_index_mask;
		iterator->squad = squad;
	}
	return squad;
}

// Lists sleeping unassigned actors and inactive squads with units for garbage_remove_next_ai_entry.
// The list holds up to 256 entries. Actors fill it first. The level and size arguments
// are unused, and the list stays empty while AI is inactive.
// Only entries with a recorded time qualify. The oldest times come first, using the last sleep time
// for actors and the last wake time for squads.
// @retail 0x1c8700
void __stdcall ai_importance_list_build(long level, s_ai_importance_list *list, long size)
{
	s_squad_actor_iterator actors;
	s_actor_view *actor;
	s_squad_pool_iterator squads;

	list->count = 0;
	list->next_entry_index = 0;
	ai_importance_actor_iterator_new(&actors);
	while ((actor = ai_importance_actor_iterator_next(&actors)) != NULL && list->count < NUMBEROF(list->entries))
	{
		if (!actor->is_awake && actor->deactivation_time != NONE)
		{
			list->entries[list->count].kind = _ai_importance_kind_actor;
			list->entries[list->count].index = actors.actor_index;
			list->entries[list->count].importance = actor->deactivation_time;
			list->count++;
		}
	}

	ai_importance_squad_iterator_new(&squads);
	s_squad_datum *squad;
	while ((squad = ai_importance_squad_iterator_next(&squads)) != NULL && list->count < NUMBEROF(list->entries))
	{
		if (!(squad->flags_low & k_squad_active_flag) && squad->unit_count > 0 && squad->activation_time != NONE)
		{
			list->entries[list->count].kind = _ai_importance_kind_squad;
			list->entries[list->count].index = squads.squad_index;
			list->entries[list->count].importance = squad->activation_time;
			list->count++;
		}
	}
	if (list->count > 0)
	{
		array_quicksort(list->entries, list->count, sizeof(s_ai_importance_entry), ai_importance_compare, NULL);
	}
}

/* Writes the position the AI uses for an object. Bipeds, vehicles and creatures use the body marker,
   possibly inherited, or their own first model node. Other unattached physics objects use the main
   body's center of mass or, without a main body, the object's world position. Everything else
   uses the center of the bounding sphere. */
// @retail 0x1caa40
void ai_object_get_position(long object_index, point3f *position)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	long type_mask = 1 << object->signed_object_type;

	if (type_mask & k_object_unit_mask)
	{
		unit_get_body_marker_position(object_index, position);
	}
	else if (type_mask & k_object_creature_flag)
	{
		unit_get_body_marker_position(object_index, position);
	}
	else if (object->parent_index == NONE && object->physlib_component_index != NONE)
	{
		object_get_center_of_mass(object_index, position);
	}
	else
	{
		*position = object->bounds_center;
	}
}

// Bit 19 of s_unit_definition::unit.flags limits the stored threat distance to four units.
// Aim assist uses the same bit to select the player scale.
struct s_ai_threat_unit_flags
{
	dword : 19;
	dword is_close_range_threat : 1;
	dword : 12;
};
CHECK_SIZE(s_ai_threat_unit_flags, sizeof(dword));

// Rounds a sighting interval in seconds to game ticks.
static inline long ai_seconds_to_ticks(real seconds)
{
	return real_to_long(g_game_time_globals->ticks_per_second * seconds);
}

// Returns the object record shared by weapons and units in the threat test.
static inline s_object_common_datum *ai_threat_object_get(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

/* Forwards an effect's request to spawn creatures if the AI is active
   and the character's own or inherited general settings identify it as a swarm. */
// @retail 0x1ca290
void ai_spawn_swarm_from_effect(long character_index, long event_duration_ticks, long source_object_index, long node_index,
	real minimum_speed, real maximum_speed, transform4x3f const *matrix)
{
	if (g_ai_shared_state->active &&
		(character_general_settings_get(character_index)->flags & k_character_swarm_flag))
	{
		swarm_request_effect_spawn(character_index, event_duration_ticks, source_object_index, node_index,
			minimum_speed, maximum_speed, matrix);
	}
}

// Returns true if it finds the next occupied slot and records its address and indices.
// Returns false at the end. Like the step in data_iterator.h, this walk tests one bitmap bit at a time.
static inline bool data_datum_iterator_next_inlined(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_next_absolute_index_inlined(data, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = data->data + data->size * index;
		iterator->index = index;
		// The salt in the slot header distinguishes successive occupants of this index.
		iterator->datum_index = (((s_record_pool_slot *)datum)->salt << k_record_pool_salt_shift) | index;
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

// Returns the index of the first awake actor that threatens a player, or NONE.
// An actor threatens a hostile player in any of these cases:
// - The player is less than 4 units away.
// - The player is less than 12 units away and was seen in the last 3 seconds, but the actor
//   neither perceives the player now nor has just lost sight.
// - The player is the actor's target, perceived or just lost, and less than 15 units away.
//   Some weapons raise this limit to their own range plus 5.
// - The player is the actor's target, remembered or being reacquired, less than 12 units away
//   and was seen in the last 5 seconds. A missing sighting counts as tick -1 in this test.
// Before these tests, the distance stored in the actor's prop reference can rule the actor out.
// Some units count only up to 4 stored units (is_close_range_threat). Beyond 15 stored units,
// a respawn blocker must target that player and have a non-idle firing state.
// Checkpoints skip this last restriction.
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
		s_prop_ref *node = (s_prop_ref *)iterator.datum;
		s_ai_prop *target;
		long actor_index;
		s_actor_view *actor;
		bool ignore;
		s_prop_tracking_view *view;
		point3f position;
		real distance;
		real range;

		// Only consider hostile references to units still under player control.
		// The threat test uses the same lookup for weapons and units. Only units have controlling_player.
		target = &((s_ai_prop *)g_props->data)[node->prop_index & k_record_pool_index_mask];
		if (!target->is_player_controlled || !target->is_hostile ||
			((s_unit_record *)ai_threat_object_get(target->object_index))->controlling_player == NONE)
		{
			continue;
		}
		actor_index = node->actor_index;
		actor = &((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask];
		ignore = false;
		if (!actor->is_awake)
		{
			ignore = true;
		}

		// The bitfield view reads the unit tag's flags as one dword. Its four-unit limit
		// applies even to checkpoints, before the check against the player's current position.
		if (!actor->is_swarm &&
			TEST_FIELD_BIT(((s_ai_threat_unit_flags *)&((s_unit_definition *)g_tag_instances[
				ai_threat_object_get(actor->unit_index)->definition_index & k_tag_index_mask].bytes)->unit.flags)->is_close_range_threat) &&
			node->distance > k_close_threat_distance)
		{
			ignore = true;
		}
		if (is_respawn_check && node->distance > k_default_threat_distance &&
			(actor->firing_state == _actor_firing_idle || actor->current_target_prop_ref_index != iterator.datum_index))
		{
			continue;
		}
		if (ignore)
		{
			continue;
		}

		// Recheck distance against the player's current position.
		view = prop_view_get_from_ref(node);
		object_get_world_position(node->object_index, &position);
		distance = (real)sqrt((position.z - actor->position.z) * (position.z - actor->position.z) +
			(position.y - actor->position.y) * (position.y - actor->position.y) +
			(position.x - actor->position.x) * (position.x - actor->position.x));

		// The next two tests count even if the player is not the actor's current target.
		// The first is for a player seen in the last three seconds whom the actor neither
		// perceives now nor has just lost. The second is for any player less than four units away.
		if (view && !(node->state >= _prop_perceived && node->state <= _prop_just_lost) && view->last_seen_time != NONE &&
			game_time - view->last_seen_time < ai_seconds_to_ticks(k_unseen_threat_sighting_seconds) &&
			k_unseen_threat_distance > distance)
		{
			return actor_index;
		}
		if (k_close_threat_distance > distance)
		{
			return actor_index;
		}
		if (actor->current_target_prop_ref_index != iterator.datum_index)
		{
			continue;
		}

		// A weapon can extend the danger radius for a target the actor perceives or has just lost.
		range = k_default_threat_distance;
		{
			long weapon_index = actor_find_active_weapon(actor_index);

			if (weapon_index != NONE)
			{
				s_character_weapon_settings *properties = (s_character_weapon_settings *)
					actor_get_character_weapon_settings(actor_index, ai_threat_object_get(weapon_index)->definition_index);

				if (properties && (properties->flags_low & k_weapon_extends_threat_range_flag))
				{
					real weapon_range = properties->maximum_firing_range + k_weapon_threat_range_margin;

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

		// A remembered or returning target within 12 units counts for five seconds after the last
		// sighting. This test treats NONE as tick -1, so it can pass near the start of the game.
		if (node->state >= _prop_remembered)
		{
			view = prop_view_get_from_ref(node);
			if (view && k_unseen_threat_distance > distance &&
				game_time - view->last_seen_time < ai_seconds_to_ticks(k_target_threat_sighting_seconds))
			{
				return actor_index;
			}
		}
	}
	return NONE;
}

// Returns true if an enemy blocks a checkpoint and writes its unit index, which can be NONE
// for a swarm. On failure, leaves the output unchanged.
// @retail 0x1ca630
bool ai_has_checkpoint_threat(long *unit_index)
{
	long actor_index = ai_find_actor_threatening_player(false);

	if (actor_index != NONE)
	{
		*unit_index = ((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].unit_index;
		return true;
	}
	return false;
}

// Tells whether an enemy threatens any player enough to block a cooperative respawn.
// @retail 0x1ca670
bool ai_is_respawn_blocked(void)
{
	return ai_find_actor_threatening_player(true) != NONE;
}

#pragma optimize("gy", off)
// Tracks shots that fall short during a biped's stationary burst while AI is active.
// Shots with the projectile's aims_with_gravity flag set do not count.
// @retail 0x1ca9f0
void __stdcall ai_on_projectile_impact(long projectile_index, long hit_object_index)
{
	if (g_ai_shared_state->active)
		actor_on_projectile_impact(projectile_index, hit_object_index);
}
#pragma optimize("gy", on)

// Marks the pool usable and releases all entries from the previous map.
PRIVATE inline void ai_pool_reset(s_record_pool *pool)
{
	pool->valid = true;
	record_pool_release_all(pool);
}

// Starts the AI for a new map. Clears the map records, rebuilds the campaign player records
// and loads the scenario's squads. In multiplayer the AI stays off.
// @retail 0x1c79e0
void ai_reset_map_state(void)
{
	if (g_current_game->game_mode == _game_mode_multiplayer)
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
		// Reset the circular projectile history. Set projectile_history.tail_index and
		// projectile_history.head_index to zero, then clear projectile_history.events.
		// Byte addressing keeps the two cursor stores before the bulk clear.
		*(short *)((byte *)g_ai_shared_state + (long)offsetof(s_ai_globals, projectile_history.tail_index)) = 0;
		*(short *)((byte *)g_ai_shared_state + (long)offsetof(s_ai_globals, projectile_history.head_index)) = 0;
		memset((byte *)g_ai_shared_state + (long)offsetof(s_ai_globals, projectile_history.events),
			0, sizeof(g_ai_shared_state->projectile_history.events));
		g_ai_shared_state->active = true;
	}
}

/* A walk over the players in g_player_records. The friendly fire test makes it separately from
   the clump. It does not visit the s_ai_player records, and it never sets player. */
struct s_ai_player_iterator
{
	s_player_datum *player;
	s_record_pool_iterator records;
};

// Writes friendly fire capsules and returns the count. Up to maximum_count come from bipeds on foot,
// first other clump members, then perceived nonhostile bipeds with body vitality left.
// Unless the player team is hostile, each player biped outside the actor's vehicle needs another
// slot, even if already included or riding in a different vehicle.
// @retail 0x1c89b0
short __stdcall ai_collect_friendly_fire_capsules(long actor_index, short maximum_count, s_ai_capsule_view *capsules)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;

	// Include other clump members on foot even without a prop reference.
	if (actor->clump_index != NONE)
	{
		s_clump_member_iterator iterator;
		s_actor_view *other;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = clump_next_member(&iterator)) != NULL)
		{
			if (iterator.index != actor_index && (short)count < maximum_count &&
				other->unit_index != NONE && other->vehicle_index == NONE)
			{
				long object_index = other->unit_index;
				if (((s_object_header_datum *)g_object_headers->data)[
					object_index & k_object_pool_index_mask].type == _object_kind_biped)
					ai_build_biped_capsule(NONE, object_index, &capsules[(short)count++]);
			}
		}
	}

	// Add perceived bipeds with their prop references, even if already in the clump pass.
	s_iterator prop_iterator;
	s_prop_node_view *node;
	prop_iterator.next = actor_get(actor_index)->first_prop_ref_index;
	while ((node = actor_next_prop(&prop_iterator)) != NULL)
	{
		// prop_node_observation returns a shorter view of the observation. The cast to the full record
		// gives access to has_depleted_body. The node lookup stays in place for inlining.
		s_actor_object_observation *state = (s_actor_object_observation *)prop_node_observation(node);
		s_ai_prop *target = &((s_ai_prop *)g_props->data)[node->prop_index & k_record_pool_index_mask];
		if (!target->is_hostile && !state->has_depleted_body &&
			node->state == _prop_perceived && state->vehicle_index == NONE)
		{
			long object_index = node->object_index;
			if (((1 << object_get(object_index)->type) & k_object_biped_flag) && (short)count < maximum_count)
			{
				ai_build_biped_capsule(prop_iterator.index, object_index, &capsules[(short)count]);
				++count;
			}
		}
	}

	// Players outside this vehicle are appended even when the limit is reached.
	if (!team_is_enemy(actor->team, k_ai_player_team))
	{
		s_ai_player_iterator iterator;
		iterator.records.data = g_player_records;
		iterator.records.index = NONE;
		s_player_datum *player;
		while ((player = (s_player_datum *)data_iterator_next_inlined(&iterator.records)) != NULL)
		{
			long object_index = player->unit_index;
			if (object_index == NONE)
				continue;
			s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
			s_object_header_datum *header = &headers[object_index & k_object_pool_index_mask];
			if (header->type != _object_kind_biped)
				continue;
			s_object_common_datum *object = header->object;
			if (object->parent_index != NONE)
			{
				long parent = object->parent_index;
				long controlling_parent_index = object_get_controlling_parent(parent);
				if (headers[controlling_parent_index & k_object_pool_index_mask].type == _object_kind_vehicle)
					parent = controlling_parent_index;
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

// Creates an actor from a character tag, resets its record and starts its root behavior.
// definition_index is the index of the character tag. Returns the actor's index, or NONE if
// definition_index is NONE or the pool is full. The character must supply or inherit general settings,
// which determine whether the actor counts toward the group assault.
// @retail 0x1dfb90
long __stdcall actor_create(long definition_index)
{
	// The definition index is on the stack to match the original's code. Its low byte holds the assault test below.
	long const *definition_reference = &definition_index;
	long result = NONE;
	if (*definition_reference != NONE)
	{
		s_record_pool *pool = g_actors;
		result = record_pool_allocate(pool);
		if (result != NONE)
		{
			// A new actor has a character but no unit or squad yet.
			long actor_offset = (result & k_record_pool_index_mask) * (long)sizeof(s_actor_view);
			s_actor_view *actor = (s_actor_view *)(pool->data + actor_offset);
			s_actor_creation_definition *definition = character_general_settings_get(*definition_reference);
			actor->character_index = *definition_reference;
			dword is_swarm = definition->flags & k_character_swarm_flag;
			actor->is_swarm = (bool)is_swarm;
			actor->behavior_class = definition->type;
			actor->unit_index = NONE;
			actor->swarm_index = NONE;
			actor->squad_index = NONE;
			actor->return_squad_index = NONE;
			actor->intended_squad_index = NONE;
			actor->reassignment_ticks = NONE;
			actor->needs_reactivation = 1;
			actor->deactivation_time = NONE;
			actor->last_active_cluster_time = NONE;
			actor->unassigned_flag = 0;
			actor->awaiting_squad_flag = 0;
			actor->awake_flag = 0;
			actor->is_cleanup_eligible = 0;
			actor->creation_time = g_game_time_globals->game_time;

			// Clear tracking and firing positions before any behavior can request them.
			actor->path_update_ticks = 0;
			actor->tracking_update_ticks = 0;
			actor->first_prop_ref_index = NONE;
			// Each tracked prop handle is cleared in two short stores.
			for (long i = 0; i < (long)(sizeof(actor->tracked_prop_ref_indices) / sizeof(short)); ++i)
				((short *)actor->tracked_prop_ref_indices)[i] = NONE;
			actor->bsp_index = g_scenario_loaded_structure;
			actor->clump_index = NONE;
			actor->highest_threat_prop_ref_index = NONE;
			actor->claimed_firing_position = g_firing_position_none;
			actor->uses_search_areas = 0;
			actor->dynamic_firing_points_index = NONE;
			actor->dynamic_firing_set_owner_index = NONE;
			actor->dynamic_firing_set_failed_update_ticks = NONE;

			// The history walk uses a separate base to match the original's code.
			// The first insertion advances the index to zero.
			s_actor_view *actor_view = (s_actor_view *)(pool->data + actor_offset);
			actor_view->position_history_index = k_firing_position_history_count - 1;
			long remaining = k_firing_position_history_count;
			s_reference *entry_reference = &actor_view->firing_position_history[0].reference;
			do
			{
				*entry_reference = g_firing_position_none;
				entry_reference = (s_reference *)((byte *)entry_reference + sizeof(actor_view->firing_position_history[0]));
			}
			while (--remaining);

			// Begin at baseline alertness with no combat orders.
			actor->activity_mode = _activity_intermediate;
			actor->alert_state = k_alert_baseline;
			actor->alert_decay_ticks = 0;
			actor->searching_flag = 0;
			actor->can_share_sightings = 0;
			actor->flying = (bool)((definition->flags >> (long)_character_flying_bit) & 1);
			actor->reached_firing_position_flag = 0;
			actor->blind_flag = 0;
			actor->is_retreat_blocked = 0;
			actor->deployable_weapon_flag = 0;
			actor->is_close_approach_enabled = 0;
			actor->is_pursuing_aggressively = 0;
			actor->has_handled_pursuit_action = 0;
			actor->avoids_vehicles = 0;

			// Start with an empty stack so the root can choose its first child.
			memset(actor->slots, 0, sizeof(actor->slots));
			// Empty slots use NONE for both the behavior type and its start tick.
			// The byte offset for actor->slots[slot_index].time matches the original's code.
			long slot_index = 0;
			do
			{
				actor->slots[slot_index].type = NONE;
				*(long *)((byte *)actor + (long)offsetof(s_actor_view, slots) +
					slot_index * (long)sizeof(s_slot) + (long)offsetof(s_slot, time)) = NONE;
				++slot_index;
			}
			while (slot_index < (long)NUMBEROF(actor->slots));
			actor->deepest_slot_index = NONE;
			if (!actor->is_swarm)
				actor_behavior_start_at_level(result, _behavior_top, NULL, 0);
			else
				actor_behavior_start_at_level(result, _behavior_swarm_root, NULL, 0);

			// No child is on cooldown and no requests or invitations are pending.
			for (long i = 0; i < (long)NUMBEROF(actor->times); ++i)
				actor->times[i] = NONE;
			long request_index = 0;
			do
			{
				actor->behavior_requests[request_index].type = NONE;
				++request_index;
			}
			while (request_index < (long)NUMBEROF(actor->behavior_requests));
			long invitation_index = 0;
			do
			{
				actor->joint_invitations[invitation_index].type = NONE;
				++invitation_index;
			}
			while (invitation_index < (long)NUMBEROF(actor->joint_invitations));

			// Start on foot with no script, vehicle or planned route.
			actor->first_command_script_index = NONE;
			actor->active_command_script_index = NONE;
			actor->path_location.sector_index = NONE;
			actor->vehicle_index = NONE;
			actor->weapon_holder_index = NONE;
			actor->has_cached_player_weight = 0;
			actor->is_driver = 0;
			actor->is_gunner = 0;
			actor->is_passenger = 0;
			actor->steering_mode = _actor_steer_unit;
			// The bulk clear resets threat levels, firing-line flags and timers, broken-surface
			// crossing permissions and the vehicle charge time. The charge time then gets NONE.
			memset(&actor->felt_threat, 0,
				offsetof(s_actor_view, can_reuse_firing_position) - offsetof(s_actor_view, felt_threat));
			// The original compiler reloads the actor offset for this reset and the parent walk.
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
			reset_actor->goal_type = _goal_none;
			reset_actor->route_status = k_route_none;

			// Wait for the first burst with no target or pending throw.
			actor->firing_state = _actor_firing_initial_delay;
			actor->moved_during_burst_flag = 1;
			actor->moving_flag = 0;
			actor->movement_aiming_valid = 0;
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
			actor->firing_pattern_blend = 1.0f;

			// Start with aim, facing and gaze along the world's forward axis.
			actor->is_weapon_lowered = 0;
			actor->override_ticks = 0;
			actor->can_play_idle_animation = 0;
			actor->idle_animation_timer = NONE;
			actor->aiming_direction = *g_real_math_forward3d;
			actor->reference_facing = *g_real_math_forward3d;
			actor->looking_direction = *g_real_math_forward3d;
			actor->aiming = 1;
			actor->weave_ticks = 0;
			actor->movement_override_flag = 0;
			actor->movement_pause_ticks = 0;
			actor->pending_animation = 0;
			actor->requires_facing_alignment_byte = 0;
			memset(&actor->vehicle_turn, 0, sizeof(actor->vehicle_turn));
			actor->stuck_flag = 0;
			actor->stuck_ticks = 0;
			actor->stuck_reference_position = *g_real_math_origin3d;
			actor->last_jump_attempt_time = NONE;
			actor->isolated_search_count = 0;
			actor->turning_in_place_flag = 0;

			// Forget previous threats and vehicle seats.
			actor->current_target_prop_ref_index = NONE;
			actor->target_marker = _string_id_none;
			actor->has_checked_target_marker = 0;
			actor->lost_contact_ticks = NONE;
			actor->threat_prop_ref_index = NONE;
			actor->sight_blocker_index = NONE;
			actor->reduces_target_bonus = 0;
			actor->last_vehicle_index = NONE;
			actor->last_seat_index = NONE;
			actor->vehicle_memory_ticks = NONE;
			actor->was_vehicle_overturned = 0;
			actor->vehicle_exit_delay_ticks = g_game_time_globals->ticks_per_second * k_actor_initial_vehicle_exit_seconds;
			actor->seat_reentry_delay_ticks = NONE;
			actor->vehicle_crouch_start_time = 0;
			actor->last_casualty_time = NONE;
			actor->transition_object_index = NONE;
			actor->transition_memory_ticks = 0;
			actor->combat_inactivity_ticks = 0;
			actor->last_damage_callout_time = NONE;

			// Reset player gaze, attention timers and damage since the last taunt.
			actor->watched_by_player = 0;
			actor->player_gaze_ticks = 0;
			actor->watching_player_index = NONE;
			actor->damage_since_taunt = 0.0f;
			actor->attention_player_slot = NONE;
			actor->player_attention_ticks = 0;
			actor->player_attention_loss_ticks = 0;

			// Read actor->character_index again and follow the character's parent links.
			// The first general settings block decides assault eligibility.
			// The parent walk stays inline to match the original's code.
			s_actor_creation_definition *assault_definition = NULL;
			byte *lookup_actor_storage = g_actors->data;
			long tag_index = ((s_actor_view *)(lookup_actor_storage + *(long const volatile *)&actor_offset))->character_index;
			while (tag_index != NONE)
			{
				s_character_definition *tag = (s_character_definition *)g_tag_instances[
					tag_index & k_tag_index_mask].bytes;
				if (tag->general_settings.count > 0)
				{
					assault_definition = (s_actor_creation_definition *)tag->general_settings.address;
					break;
				}
				tag_index = tag->parent_index;
			}
			if (assault_definition)
			{
				// The original stores this flag in the low byte of definition_index after its last use.
				byte &assault_eligible = *(byte *)&definition_index;
				assault_eligible = (byte)((assault_definition->flags >> (long)_character_assault_bit) & 1);
				if (assault_eligible)
					++g_ai_assault_state->eligible_actor_count;
			}
		}
	}
	return result;
}

// Returns true if the shot from origin to origin + direction clears the collected friendly bipeds.
// Skips excluded_object. If supplied, blocking_index gets the prop reference index stored with
// the first blocking capsule in collection order, or NONE if the shot clears or the blocker has no reference.
// Capsules from the clump pass always store NONE, even when the actor has a reference to the blocker.
// @retail 0x1c8d20
bool ai_firing_line_is_clear(long actor_index, long excluded_object, point3f const *origin,
	vector3f const *direction, long *blocking_index)
{
	bool result = true;
	long blocker = NONE;
	// The collector appends players even when the other bipeds fill the array. On the console they run past its end.
	s_ai_capsule_view capsules[k_maximum_friendly_fire_capsules PORT_ONLY(+ MAXIMUM_CAMPAIGN_PLAYERS)];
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
				&capsules[i].center, &capsules[i].axis, capsules[i].radius);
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

/* Updates the team, hostility and alliance of each shared prop known to an awake actor.
   If the actor has its own tracking record for the prop, update its target score there. */
// @retail 0x1c9a00
void ai_refresh_prop_teams(void)
{
	s_actor_iterator iterator;
	actor_iterator_initialize(&iterator, true);
	s_actor_view *actor;
	while ((actor = (s_actor_view *)actor_iterator_advance(&iterator)) != NULL)
	{
		s_iterator prop_iterator;
		s_prop_node_view *node;
		prop_iterator.next = actor_get(iterator.actor_index)->first_prop_ref_index;
		while ((node = actor_next_prop(&prop_iterator)) != NULL)
		{
			s_unit_record *object = UNIT_RECORD_AT(node->object_index);
			s_ai_prop *target = &((s_ai_prop *)g_props->data)[node->prop_index & k_record_pool_index_mask];
			s_prop_view_fields *view = prop_node_view(node);
			target->team = object->team;
			target->is_hostile = game_is_team_hostile(actor->team, target->team);
			target->has_been_friendly = game_has_team_alliance(actor->team, target->team);
			if (view)
				view->target_score = actor_score_target(iterator.actor_index, prop_iterator.index);
		}
	}
}
