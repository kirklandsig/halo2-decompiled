// @flags /O2 /arch:SSE /Gr
/* Regroup players after a BSP switch or a respawn. A unit that cannot be placed
   can wait out of sight for the next attempt. */

#include <math.h>
#include "game_loop.h"
#include "object_tag_definitions.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "player_relocation.h"
#include "object_queries.h"
#include "unit_requests.h"
#include "vehicles.h"
#include "trigger_volumes.h"
#include "radar_blips.h"
#include "player_lifecycle.h"
#include "player_interaction.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "unit_object_type.h"
#include "render_light_setup.h"
#include "moving_platform_velocity.h"
#include "game_havok_world.h"
#include "simulation_entity_create.h"
#if GAME_BUILD
#include "campaign_players.h"
#include "object_deletion.h"
#include "object_list_creation.h"
#endif

// Direct writes to the member make the port read a full dword for a word update.
#define PLATFORM_FLAGS(biped) (*(word *)((byte *)(biped) + offsetof(s_object_common_datum, rigid_body_flags)))

enum
{
	k_campaign_start_slots = 2,
	k_teleport_direction_count = 9,
	k_teleport_random_attempts = 8,
	k_sensor_sample_count = 10,
	k_sensor_user_count = 4,
	k_sensor_object_count = 16,
	k_random_direction_count = sizeof(g_random_unit_vector_table) / sizeof(vector3f)
};

enum e_teleport_pass
{
	_teleport_ignore_root = 0,
	_teleport_include_root,
	k_teleport_pass_count
};

enum
{
	_was_carried_by_platform_bit = 1,
	_carried_by_platform_bit = 2,
	k_was_carried_by_platform = 1 << _was_carried_by_platform_bit,
	k_carried_by_platform = 1 << _carried_by_platform_bit,
	k_player_teleport_effect = 0x2000
};

#define k_teleport_lift 0.03280000016093254f
#define k_vehicle_minimum_radius 2.0f
#define k_unit_minimum_radius 0.35f
#define k_teleport_search_radius 1.0f
#define k_biped_radii_from_target 3.0f
#define k_diagonal_component 0.7071067690849304f
#define k_space_diagonal_component 0.5773502588272095f
#define k_full_yaw_turn 6.2831854820251465f
#define k_wake_speed_squared 0.0001f

// Only the counts and the search timer are cleared by motion_sensor_reset in radar_blips.cpp.
struct s_relocation_sensor_sample
{
	byte blips[0x40];
	long count;
};
CHECK_SIZE(s_relocation_sensor_sample, 0x44);

struct s_relocation_sensor
{
	s_relocation_sensor_sample samples[k_sensor_sample_count];
	long objects[k_sensor_object_count];
	long nearby_count;
	long other_count;
};
CHECK_OFFSET(s_relocation_sensor, nearby_count, 0x2e8);
CHECK_SIZE(s_relocation_sensor, 0x2f0);

struct s_relocation_sensor_globals
{
	s_relocation_sensor players[k_sensor_user_count];
	long sample_index;
	long update_ticks;
};
CHECK_OFFSET(s_relocation_sensor_globals, update_ticks, 0xbc4);
CHECK_SIZE(s_relocation_sensor_globals, 0xbc8);

bool __stdcall player_teleport_near_target(long player_index, long target_index, point3f const *position, bool play_effect);

// Get out of the seat first. Raise the destination slightly for a placement on foot.
// @retail 0x14e970
bool player_teleport_biped(long player_index, long target_index, point3f const *position)
{
	long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
	s_object *unit = object_try_get(unit_index, k_object_biped_flag);
	bool result = false;
	if (unit)
	{
		if (((s_object_common_datum *)unit)->parent_index != NONE)
			unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
		point3f adjusted;
		real offset = k_teleport_lift;
		adjusted.x = offset * g_real_math_up3d->i + position->x;
		adjusted.y = offset * g_real_math_up3d->j + position->y;
		adjusted.z = offset * g_real_math_up3d->k + position->z;
		result = player_teleport_near_target(player_index, target_index, &adjusted, false);
	}
	return result;
}

#if GAME_BUILD // a campaign on one screen for three or four, whose levels and scripts are made for two
void player_reserve_unit_for_respawn(long player_index, long target_index);
void players_start_countdown(void);

static bool campaign_has_extra_players()
{
	return g_current_game->game_type == _game_state_campaign && port_campaign_players() > k_campaign_start_slots
		&& ((s_players_globals *)g_local_player_assignments)->player_count > k_campaign_start_slots;
}

static void players_iterator_begin(s_data_datum_iterator *iterator)
{
	iterator->data = g_player_records;
	iterator->index = NONE;
	iterator->datum_index = NONE;
}

static long next_player_unit(s_data_datum_iterator *iterator)
{
	while (data_datum_iterator_next(iterator))
		if (((s_player_datum *)iterator->datum)->unit_index != NONE)
			return ((s_player_datum *)iterator->datum)->unit_index;
	return NONE;
}

/* A level has starting places for two players. For one who finds none free in a campaign of three or four: the
   unit of the first teammate who has one, or NONE. */
long campaign_find_unit_to_start_beside(long player_index)
{
	if (!campaign_has_extra_players())
		return NONE;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long unit_index = next_player_unit(&iterator);
	return iterator.datum_index == player_index ? next_player_unit(&iterator) : unit_index;
}

/* An initial spawn has no countdown to pick a teammate. Keep the new unit until every
   place has been tried, then keep it for the next tick if none was clear. */
bool campaign_start_beside_teammate(long player_index)
{
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long last_teammate = NONE;
	long unit_index;
	while ((unit_index = next_player_unit(&iterator)) != NONE)
	{
		if (iterator.datum_index == player_index)
			continue;
		s_object_common_datum *unit = (s_object_common_datum *)object_try_get(unit_index, k_object_unit_mask);
		if (!unit)
			continue;
		last_teammate = unit_index;
		point3f position = unit->bounds_center;
		if (player_teleport_biped(player_index, last_teammate, &position))
			return true;
	}
	player_reserve_unit_for_respawn(player_index, last_teammate);
	return false;
}

void campaign_release_kept_unit(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->kept_unit_index != NONE && g_current_game->game_type == _game_state_campaign &&
		port_campaign_players() > k_campaign_start_slots)
	{
		long unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		object_request_deletion(unit_index);
	}
}

/* The units of the living players, in the players' order, and NONE behind them. */
static long campaign_player_units(long units[MAXIMUM_CAMPAIGN_PLAYERS])
{
	for (long i = 0; i < MAXIMUM_CAMPAIGN_PLAYERS; ++i)
		units[i] = NONE;
	long count = 0;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	while (count < MAXIMUM_CAMPAIGN_PLAYERS && (units[count] = next_player_unit(&iterator)) != NONE)
		++count;
	return count;
}

/* A script takes its two players from the first two entries of this list. They are the first two living players,
   the second one ahead as in the original, and a third and a fourth player come behind them. */
bool campaign_list_player_units(long list_index)
{
	if (!campaign_has_extra_players())
		return false;
	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	long count = campaign_player_units(units);
	for (long i = k_campaign_start_slots; i < count; ++i)
		object_list_prepend(list_index, units[i]);
	for (long i = 0; i < count && i < k_campaign_start_slots; ++i)
		object_list_prepend(list_index, units[i]);
	return true;
}

/* For the unit of a player whom scripts know: the unit of the player who does the same. The third goes with the
   first, the fourth with the second. */
long campaign_script_partner(long unit_index)
{
	if (unit_index == NONE || !campaign_has_extra_players())
		return NONE;

	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	long count = campaign_player_units(units);
	for (long i = k_campaign_start_slots; i < count; ++i)
		if (units[i - k_campaign_start_slots] == unit_index)
			return units[i];
	return NONE;
}

/* A script has seated one of its two players in a machine, and has none for the others. They wait like a player
   who fell, and come back once a teammate is on foot. */
void campaign_players_wait_for_rider(long rider_index)
{
	if (rider_index == NONE || !campaign_has_extra_players())
		return;

	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	long count = campaign_player_units(units);
	if (rider_index != units[0] && rider_index != units[1])
		return;
	for (long i = k_campaign_start_slots; i < count; ++i)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(units[i], k_object_unit_mask);
		player_reserve_unit_for_respawn(unit->controlling_player, rider_index);
	}
	// One who found no room where the script put the players before has a kept unit already, and a retry pending.
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	while (data_datum_iterator_next(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;
		player->waits_for_ride = player->kept_unit_index != NONE;
	}
	((s_players_globals *)g_local_player_assignments)->is_respawn_pending = false;
	players_start_countdown();
}

bool campaign_all_players_ride()
{
	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	long count = campaign_player_units(units);
	for (long i = 0; i < count; ++i)
		if (object_get_root(units[i]) == units[i])
			return false;
	return true;
}

static void campaign_retry_placement()
{
	// As after a BSP switch, wait for the scene to end even on difficulties
	// where a dead player cannot respawn.
	s_players_globals *state = (s_players_globals *)g_local_player_assignments;
	state->is_respawn_pending = true;
	state->bypass_respawn_checks = true;
	state->respawn_delay_ticks = 0;
}

void campaign_players_follow_placed_unit(long unit_index)
{
	long partner = campaign_script_partner(unit_index);
	if (partner == NONE || object_get_root(partner) == object_get_root(unit_index))
		return;
	s_unit_record *unit = (s_unit_record *)object_try_get(partner, k_object_unit_mask);
	s_object_common_datum *placed = (s_object_common_datum *)object_try_get(unit_index, k_object_unit_mask);
	if (!unit || unit->controlling_player == NONE || !placed)
		return;
	point3f position = placed->bounds_center;
	if (!player_teleport_biped(unit->controlling_player, unit_index, &position))
		campaign_retry_placement();
}

void campaign_players_hide_with_unit(long unit_index, bool hidden)
{
	long partner = campaign_script_partner(unit_index);
	if (partner != NONE)
		object_hide_or_show(partner, hidden);
}
#endif

// After a BSP switch, leaves riders on the target's root object in place. Other riders try the alternate
// position with an eligible vehicle or request an exit. If placement on foot fails, requests an immediate
// respawn that bypasses the usual delay and safety checks.
// @retail 0x14e0f0
void __stdcall player_relocate_on_bsp_switch(long player_index, long target_index, point3f const *position,
	point3f const *alternate)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_object_common_datum *unit = headers[unit_index & 0xffff].object;
		long parent = unit->parent_index;
		if (parent != NONE && object_get_root(parent) != object_get_root(target_index))
		{
			long root = object_get_root(unit_index);
			bool moved = false;
			if (alternate && (1 << headers[root & 0xffff].type) & k_object_vehicle_flag)
				if (vehicle_can_relocate_with_player(root))
					moved = player_teleport_near_target(player_index, NONE, alternate, true);
			if (moved)
				return;
			unit_request_by_type(player->unit_index, _unit_request_vehicle_exit_immediate);
		}
		if (unit->parent_index == NONE)
		{
			if (!player_teleport_near_target(player_index, target_index, position, true))
			{
				s_players_globals *state = (s_players_globals *)g_local_player_assignments;
				state->is_respawn_pending = true;
				state->bypass_respawn_checks = true;
				state->respawn_delay_ticks = 0;
			}
		}
	}
}

/* Search behind the target first, then to either side and along the diagonals. */
extern vector3f const g_player_teleport_offset_table[k_teleport_direction_count] =
{
	{1, 0, 0},
	{0, 1, 0},
	{0, -1, 0},
	{k_diagonal_component, -k_diagonal_component, 0},
	{k_diagonal_component, k_diagonal_component, 0},
	{k_space_diagonal_component, k_space_diagonal_component, k_space_diagonal_component},
	{k_space_diagonal_component, k_space_diagonal_component, -k_space_diagonal_component},
	{k_space_diagonal_component, -k_space_diagonal_component, k_space_diagonal_component},
	{k_space_diagonal_component, -k_space_diagonal_component, -k_space_diagonal_component}
};

// Keep the frame construction out of line in the placement search.
__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up);

// These lookups keep the byte stride so the compiler can reuse it for the type test.
static inline s_object_header_datum *relocation_header(long index)
{
	return (s_object_header_datum *)(g_object_headers->data + (index & 0xffff) * (long)sizeof(s_object_header_datum));
}

static inline s_object_common_datum *relocation_object(long index)
{
	return *(s_object_common_datum **)(g_object_headers->data + (index & 0xffff) * (long)sizeof(s_object_header_datum) +
		offsetof(s_object_header_datum, object));
}

// Hides and detaches a unit after a failed move. The next spawn can reuse it.
// The player's previous unit becomes the target if supplied, or the hidden unit otherwise.
// @retail 0x14ee20
void player_reserve_unit_for_respawn(long player_index, long target_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
		// Keep the separate lookup used to save the old unit before changing ownership.
		s_player_datum *record = PLAYER_DATUM_AT(player_index);
		record->previous_unit_index = record->unit_index;
		player_set_unit(player_index, NONE);
		players_update_dead_flags();
		object_make_inactive(unit_index);
		object_hide_or_show(unit_index, true);
		if (target_index != NONE)
			player->previous_unit_index = target_index;
		// A hidden unit must not start the countdown to revert the game.
		s_game_players_view *state = (s_game_players_view *)g_local_player_assignments;
		state->every_player_is_dead = false;
		state->any_player_dead = false;
		if (unit->parent_index != NONE)
			object_detach_by_type(unit_index);
#if GAME_BUILD
		// Two players can need their units back at the same time. The player's own
		// kept unit follows the player through a slot swap and a checkpoint.
		if (campaign_has_extra_players())
		{
			player->kept_unit_index = unit_index;
			players_update_dead_flags();
			if (target_index == NONE && !player->is_initial_spawn)
				campaign_retry_placement();
			return;
		}
#endif
		((s_players_globals *)g_local_player_assignments)->reserved_unit_index = unit_index;
	}
}

/* Returns the point at a scaled offset from the position of a frame, along the axes of the frame. */
static inline void transform_offset_point(transform4x3f const *frame, real scale, vector3f const *offset, point3f *point)
{
	real x = offset->i;
	real y = offset->j;
	real z = offset->k;

	if (scale != 1.0f)
	{
		x *= scale;
		y *= scale;
		z *= scale;
	}
	point->x = frame->up.i * z + frame->left.i * y + frame->forward.i * x + frame->position.x;
	point->y = frame->up.j * z + frame->left.j * y + frame->forward.j * x + frame->position.y;
	point->z = frame->up.k * z + frame->left.k * y + frame->forward.k * x + frame->position.z;
}

/* If the target is riding, search around its carrier. For a free target or
   no target, try the supplied position directly. Keep a failed move for respawn
   unless another teammate can still be tried at the start of a campaign. */
// @retail 0x14e200
bool __stdcall player_teleport_near_target(long player_index, long target_index, point3f const *position, bool play_effect)
{
	// Keep the two reads of the header array separate across the root lookups.
	s_record_pool volatile const *objects = g_object_headers;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	s_unit_record *unit = (s_unit_record *)((s_object_header_datum *)objects->data)[unit_index & 0xffff].object;
	real horizontal;
	bool result = false;
	if (target_index != NONE && object_get_root(target_index) != target_index)
	{
		long root = object_get_root(unit_index);
		long target_root = object_get_root(target_index);
		s_object_header_datum *headers = (s_object_header_datum *)objects->data;
		s_object_common_datum *target = headers[target_root & 0xffff].object;
		real placement_radius = (bool)(((dword)(1 << headers[root & 0xffff].type) >> _object_kind_vehicle) & 1)
			? k_vehicle_minimum_radius : k_unit_minimum_radius;

		// Search opposite the direction of travel. At rest use the target's own axes.
		vector3f direction = target->linear_velocity;
		target_index = target_root;
		horizontal = direction.j * direction.j;
		horizontal += direction.i * direction.i;
		if (!(horizontal > 0.0f))
		{
			if (target->forward.k < k_diagonal_component)
				direction = target->forward;
			else
				direction = target->up;
		}

		// Leave room for the biped outside the target's bounding sphere.
		s_biped_definition const *definition =
			(s_biped_definition const *)g_tag_instances[unit->definition_index & 0xffff].bytes;
		real search_radius = definition->biped.physics.radius;
		real offset_scale = search_radius * k_biped_radii_from_target + target->bounds_radius;
		direction.i = 0.0f - direction.i;
		direction.j = 0.0f - direction.j;
		direction.k = 0.0f;
		vector3f_normalize_get_length(&direction);
		transform4x3f frame;
		matrix4x3_from_position_and_axes(&frame, &target->bounds_center, &direction, g_real_math_up3d);
		/* Try nine offsets around the target's root, each with up to eight random alternatives.
		   The first pass ignores the root for collisions. The second includes it. */
		long pass = target_root == NONE ? _teleport_include_root : _teleport_ignore_root;
		while (!result && pass < k_teleport_pass_count)
		{
			long ignore = pass == _teleport_ignore_root ? target_root : NONE;
			for (unsigned short offset_index = 0; offset_index < k_teleport_direction_count && !result; ++offset_index)
			{
				point3f placed;

				transform_offset_point(&frame, offset_scale, &g_player_teleport_offset_table[(short)offset_index], &placed);
				result = object_move_to_clear_spot(root, ignore, &placed, NULL,
					placement_radius, k_teleport_search_radius, 0);
				if (!result)
				{
					for (short attempt = 0; attempt < k_teleport_random_attempts && !result; ++attempt)
					{
						g_random_seeds->deterministic_seed =
							g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
						vector3f random_offset = g_random_unit_vector_table[
							(short)(((g_random_seeds->deterministic_seed >> 16) * k_random_direction_count) >> 16)];
						point3f candidate;
						candidate.x = random_offset.i * search_radius + placed.x;
						candidate.y = random_offset.j * search_radius + placed.y;
						candidate.z = random_offset.k * search_radius + placed.z;
						result = object_move_to_clear_spot(root, ignore, &candidate, NULL,
							placement_radius, k_teleport_search_radius, 0);
					}
				}
			}
			++pass;
		}
	}
	else
	{
		long root = object_get_root(unit_index);
		result = object_move_to_clear_spot(root, target_index, position, NULL, 0, k_teleport_search_radius, 0);
	}

	// Reject a spot that would send the player straight into another BSP switch.
	player->cluster_index = NONE;
	if (result)
	{
		s_loaded_scenario const *scenario = g_scenario;
		for (short i = 0; i < scenario->relocation_count; ++i)
		{
			s_bsp_switch_trigger const *trigger = &((s_bsp_switch_trigger const *)scenario->relocations)[i];
			if (trigger->source_bsp_index == g_scenario_loaded_structure &&
				trigger_volume_contains_object(player->unit_index, trigger->trigger_volume_index))
			{
				result = false;
				break;
			}
		}
	}
	if (result)
	{
		/* Clear the unit's velocity and reset the local motion sensor. */
		unit->linear_velocity = *g_real_math_zero_vector3d;
		if (player->user_index != NONE)
		{
			s_relocation_sensor_globals *sensor_globals = (s_relocation_sensor_globals *)g_motion_sensor_globals;
			// Keep the byte stride so the compiler computes the address before clearing the timer.
			s_relocation_sensor *sensor = (s_relocation_sensor *)((byte *)sensor_globals +
				player->user_index * (long)sizeof(s_relocation_sensor));
			sensor_globals->update_ticks = 0;
			sensor->other_count = 0;
			sensor->nearby_count = 0;
			long i = 0;
			do
			{
				sensor->samples[i].count = 0;
				i++;
			}
			while (i < k_sensor_sample_count);
		}
		if (target_index != NONE)
		{
			/* Match the facing of the target's root. Two bipeds can also share platform motion. */
			s_object_common_datum *target = relocation_object(target_index);
			vector3f direction = target->forward;
			unit->facing_goal = direction;
			unit->aim_goal = direction;
			unit->look_goal = direction;
			if (player->user_index != NONE)
			{
				s_player_control_view *view = &g_player_control_globals->entries[player->user_index];
				s_view_angles *angles = &view->angles;
				angles->yaw = (real)atan2(direction.j, direction.i);
				horizontal = direction.i * direction.i;
				horizontal += direction.j * direction.j;
				angles->pitch = (real)atan2(direction.k, sqrt(horizontal));
				if (view->yaw < 0.0f)
					view->yaw += k_full_yaw_turn;
			}
			if (((1 << relocation_header(target_index)->type) & k_object_biped_flag) &&
				((1 << relocation_header(player->unit_index)->type) & k_object_biped_flag))
			{
				vector3f velocity;
				if (object_get_platform_velocity(target_index, &velocity, false))
				{
					// Carry both ticks of contact history over to the arriving biped.
					s_biped_record *current = (s_biped_record *)relocation_object(player->unit_index);
					target = relocation_object(target_index);
					if ((bool)((target->rigid_body_flags >> _was_carried_by_platform_bit) & 1))
						PLATFORM_FLAGS(current) |= k_was_carried_by_platform;
					else
						PLATFORM_FLAGS(current) &= ~k_was_carried_by_platform;
					if ((bool)((target->rigid_body_flags >> _carried_by_platform_bit) & 1))
						PLATFORM_FLAGS(current) |= k_carried_by_platform;
					else
						PLATFORM_FLAGS(current) &= ~k_carried_by_platform;
					current->platform_index = target->platform_index;
					current->carrier_object_index = ((s_biped_record *)target)->carrier_object_index;
					current->settled_carrier_index = ((s_biped_record *)target)->settled_carrier_index;

					// Moving platforms must wake the biped for the next physics update.
					long current_index = player->unit_index;
					object_store_velocities(current_index, &velocity, NULL, false);
					havok_object_set_velocity(current_index, &velocity, NULL, 1);
					if (velocity.j * velocity.j + velocity.k * velocity.k + velocity.i * velocity.i > k_wake_speed_squared)
					{
						object_set_physics_at_rest(current_index, false);
						object_wake_with_parents(current_index);
						object_request_late_update(current_index);
					}
				}
			}
		}
		// players_late_update plays the effect at the new position.
		if (play_effect)
			player->flags_word |= k_player_teleport_effect;
	}
	else
	{
#if GAME_BUILD
		// At the start of a level another teammate may still have room.
		if (target_index != NONE && !play_effect && player->is_initial_spawn && campaign_has_extra_players())
			return false;
#endif
		player_reserve_unit_for_respawn(player_index, target_index);
	}
	return result;
}
