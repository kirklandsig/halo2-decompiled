// @flags /O2 /arch:SSE /Gr
/* Moves players after a switch to another part of the level (a BSP), at spawn or respawn,
   or at a level script's request. A unit that cannot be placed can wait out of sight.
   Start at player_relocate_on_bsp_switch and player_teleport_biped.
   Both use player_teleport_near_target to find a clear spot.
   The root is the top of an object's parent chain, such as a driver's vehicle,
   or the object itself if it has no parent. */

#include <math.h>
#include "game_loop.h"
#include "biped_platform_contact.h"
#include "local_players.h"
#include "object_function_lookup.h"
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
#include "vector_magnitudes.h"
#include "moving_platform_velocity.h"
#include "game_havok_world.h"
#include "simulation_entity_create.h"
#include "campaign_players.h"
#include "port_differences.h"

// Direct writes to the member make the port read a full dword for a word update.
#define PLATFORM_FLAGS(biped) (*(word *)((byte *)(biped) + offsetof(s_object_common_datum, rigid_body_flags)))

enum
{
	k_teleport_direction_count = 9,
	k_teleport_random_attempts = 8,
	k_random_direction_count = sizeof(g_random_unit_vector_table) / sizeof(vector3f)
};

enum e_teleport_pass
{
	_teleport_check_path_from_root = 0,
	_teleport_skip_path_check,
	k_teleport_pass_count
};

#define k_teleport_lift 0.0328f
#define k_vehicle_minimum_radius 2.0f
#define k_unit_minimum_radius 0.35f
#define k_teleport_search_radius 1.0f
#define k_biped_radii_from_target 3.0f
#define k_diagonal_component 0.70710677f
#define k_space_diagonal_component 0.57735026f
#define k_wake_speed_squared 0.0001f

bool __stdcall player_teleport_near_target(long player_index, long target_object_index, point3f const *position, bool play_effect);

// Tries to teleport the player's biped and returns true if the search and BSP switch check succeed.
// Always supply a position. The search starts just above it or around an attached target's root.
// An attached biped requests an immediate exit. Failure can leave the player without a unit.
// @retail 0x14e970
bool player_teleport_biped(long player_index, long target_object_index, point3f const *position)
{
	long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
	s_object_common_datum *unit = (s_object_common_datum *)object_try_get(unit_index, k_object_biped_flag);
	bool result = false;
	if (unit)
	{
		if (unit->parent_index != NONE)
			unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
		point3f adjusted;
		real offset = k_teleport_lift;
		adjusted.x = offset * g_real_math_up3d->i + position->x;
		adjusted.y = offset * g_real_math_up3d->j + position->y;
		adjusted.z = offset * g_real_math_up3d->k + position->z;
		result = player_teleport_near_target(player_index, target_object_index, &adjusted, false);
	}
	return result;
}

// Regroups the player with the target after a BSP switch. Riders on the target's root stay put.
// Other riders try the alternate position with an eligible vehicle or request an immediate exit.
// If vehicle placement fails, the port keeps the unit for the exit. The console gives it up first.
// Only unattached units try on foot. Failure requests a respawn without delay or danger checks.
// @retail 0x14e0f0
void __stdcall player_relocate_on_bsp_switch(long player_index, long target_object_index, point3f const *position,
	point3f const *alternate)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
		s_object_common_datum *unit = headers[unit_index & k_object_pool_index_mask].object;
		long parent_index = unit->parent_index;
		if (parent_index != NONE && object_get_root(parent_index) != object_get_root(target_object_index))
		{
			long root = object_get_root(unit_index);
			bool moved = false;
			if (alternate && (1 << headers[root & k_object_pool_index_mask].type) & k_object_vehicle_flag)
				if (vehicle_can_relocate_with_player(root))
					moved = player_teleport_near_target(player_index, NONE, alternate, true);
			if (moved)
				return;
			unit_request_by_type(player->unit_index, _unit_request_vehicle_exit_immediate);
		}
		if (unit->parent_index == NONE)
		{
			if (!player_teleport_near_target(player_index, target_object_index, position, true))
			{
				// The shared respawn request follows the local assignments in s_players_globals.
				s_players_globals *state = (s_players_globals *)g_local_player_assignments;
				state->is_respawn_pending = true;
				state->bypass_respawn_checks = true;
				state->respawn_delay_ticks = 0;
			}
		}
	}
}

/* The directions to try around the target's root, in order. The search starts opposite the root's
   horizontal motion, then tries either side and the diagonals. Without horizontal motion, it starts
   opposite the horizontal component of the root's forward axis, or its up axis if it faces steeply upward. */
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

// Builds a coordinate frame from a position and the forward and up directions.
// The placement search builds its frame in a separate call to match the original's code.
__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
	vector3f const *forward, vector3f const *up);

// Returns the object's pool header. The companion lookup, relocation_object(index),
// returns relocation_header(index)->object.
// These lookups keep the byte stride so the compiler can reuse it for the type test.
static inline s_object_header_datum *relocation_header(long index)
{
	return (s_object_header_datum *)(g_object_headers->data +
		(index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum));
}

static inline s_object_common_datum *relocation_object(long index)
{
	return *(s_object_common_datum **)(g_object_headers->data +
		(index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum) + offsetof(s_object_header_datum, object));
}

// Hides and detaches the player's unit for reuse at a later spawn. Leaving a seat reveals it again.
// Until the player has a unit, previous_unit_index names the target or, without one, the saved unit.
// Its root supplies the player's last known cluster, the region of the level the player occupied.
// @retail 0x14ee20
void player_reserve_unit_for_respawn(long player_index, long target_object_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);
		// The player is looked up again to match the original's code. The old unit index is saved
		// before player_set_unit clears it.
		s_player_datum *record = PLAYER_DATUM_AT(player_index);
		record->previous_unit_index = record->unit_index;
		player_set_unit(player_index, NONE);
		players_update_dead_flags();
		object_make_inactive(unit_index);
		object_hide_or_show(unit_index, true);
		if (target_object_index != NONE)
			player->previous_unit_index = target_object_index;
		// Prevent a revert countdown. After the initial spawn, a player with only a kept unit
		// counts as neither alive nor dead when campaign_keep_unit recalculates the flags.
		s_local_player_assignments *state = g_local_player_assignments;
		state->every_player_is_dead = false;
		state->any_player_dead = false;
		if (unit->parent_index != NONE)
			object_detach_by_type(unit_index);
		PORT_LEAVE_IF(campaign_keep_unit(player_index, unit_index, target_object_index));
		// The full record also holds the unit reserved for the next spawn.
		((s_players_globals *)g_local_player_assignments)->reserved_unit_index = unit_index;
	}
}

/* Writes the point at a scaled offset from the frame's position, along the frame's axes. */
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

// Tries to move the player's root near an attached target's root or the supplied position.
// Returns true if the search succeeds and the unit's bounds center lies outside all switch volumes
// for the current BSP. Failure can leave the object moved and reserves the unit unless the port can retry.
// @retail 0x14e200
bool __stdcall player_teleport_near_target(long player_index, long target_object_index, point3f const *position, bool play_effect)
{
	// Reread the header array after finding an attached target's root to match the original's code.
	s_record_pool volatile const *objects = g_object_headers;
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	s_unit_record *unit =
		(s_unit_record *)((s_object_header_datum *)objects->data)[unit_index & k_object_pool_index_mask].object;
	real horizontal_length_squared;
	bool result = false;
	if (target_object_index != NONE && object_get_root(target_object_index) != target_object_index)
	{
		long root = object_get_root(unit_index);
		long target_root = object_get_root(target_object_index);
		s_object_header_datum *headers = (s_object_header_datum *)objects->data;
		s_object_common_datum *target = headers[target_root & k_object_pool_index_mask].object;
		real minimum_radius =
			(bool)(((dword)(1 << headers[root & k_object_pool_index_mask].type) >> _object_kind_vehicle) & 1)
			? k_vehicle_minimum_radius : k_unit_minimum_radius;

		// Search opposite the root's horizontal motion, or behind it if still.
		// Use its up axis instead of forward if it faces steeply upward.
		vector3f direction = target->linear_velocity;
		// On success, this root also supplies the arriving unit's facing goal.
		target_object_index = target_root;
		horizontal_length_squared = direction.j * direction.j;
		horizontal_length_squared += direction.i * direction.i;
		if (!(horizontal_length_squared > 0.0f))
		{
			if (target->forward.k < k_diagonal_component)
				direction = target->forward;
			else
				direction = target->up;
		}

		// Leave room for the biped outside the target's bounding sphere.
		s_biped_definition const *definition =
			(s_biped_definition const *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;
		real biped_radius = definition->biped.physics.radius;
		real offset_scale = biped_radius * k_biped_radii_from_target + target->bounds_radius;
		direction.i = 0.0f - direction.i;
		direction.j = 0.0f - direction.j;
		direction.k = 0.0f;
		vector3f_normalize_get_length(&direction);
		transform4x3f frame;
		matrix4x3_from_position_and_axes(&frame, &target->bounds_center, &direction, g_real_math_up3d);

		/* Try nine offsets with up to eight random alternatives each. For player-controlled objects,
		   the first pass checks the path between the centers of mass inside the search box, ignoring
		   the target root's physics component. The second pass skips the path check. */
		long pass = target_root == NONE ? _teleport_skip_path_check : _teleport_check_path_from_root;
		while (!result && pass < k_teleport_pass_count)
		{
			long ignore_index = pass == _teleport_check_path_from_root ? target_root : NONE;
			for (unsigned short offset_index = 0; offset_index < k_teleport_direction_count && !result; ++offset_index)
			{
				point3f placed;

				transform_offset_point(&frame, offset_scale, &g_player_teleport_offset_table[(short)offset_index], &placed);
				result = object_move_to_clear_spot(root, ignore_index, &placed, NULL,
					minimum_radius, k_teleport_search_radius, false);
				if (!result)
				{
					// Vary the candidate by one biped radius before trying the next direction.
					for (short attempt = 0; attempt < k_teleport_random_attempts && !result; ++attempt)
					{
						g_random_seeds->deterministic_seed =
							g_random_seeds->deterministic_seed * k_object_random_multiplier + k_object_random_increment;
						vector3f random_offset = g_random_unit_vector_table[
							(short)(((g_random_seeds->deterministic_seed >> k_object_random_shift) *
							 k_random_direction_count) >> k_object_random_shift)];
						point3f candidate;
						candidate.x = random_offset.i * biped_radius + placed.x;
						candidate.y = random_offset.j * biped_radius + placed.y;
						candidate.z = random_offset.k * biped_radius + placed.z;
						result = object_move_to_clear_spot(root, ignore_index, &candidate, NULL,
							minimum_radius, k_teleport_search_radius, false);
					}
				}
			}
			++pass;
		}
	}
	else
	{
		long root = object_get_root(unit_index);
		result = object_move_to_clear_spot(root, target_object_index, position, NULL, 0, k_teleport_search_radius, false);
	}

	// Reject a spot that puts the unit's bounds center inside a trigger for another BSP switch.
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
		/* Clear linear velocity before applying platform motion and reset the local motion sensor. */
		unit->linear_velocity = *g_real_math_zero_vector3d;
		if (player->user_index != NONE)
		{
			s_motion_sensor_globals *sensor_globals = g_motion_sensor_globals;
			// As in motion_sensor_reset, only the counts and the shared search timer are cleared.
			// The sensor is sensor_globals->players[player->user_index].
			// The byte stride makes the compiler compute the address before clearing the timer.
			s_motion_sensor_player *sensor = (s_motion_sensor_player *)((byte *)sensor_globals +
				player->user_index * (long)sizeof(s_motion_sensor_player));
			sensor_globals->update_ticks = 0;
			sensor->other_count = 0;
			sensor->player_unit_count = 0;
			long i = 0;
			do
			{
				sensor->samples[i].count = 0;
				i++;
			}
			while (i < k_sensor_sample_count);
		}
		if (target_object_index != NONE)
		{
			// Align the unit's facing, aim and look goals and the local view with the target's root.
			s_object_common_datum *target = relocation_object(target_object_index);
			vector3f direction = target->forward;
			unit->facing_goal = direction;
			unit->aim_goal = direction;
			unit->look_goal = direction;
			if (player->user_index != NONE)
			{
				s_player_control_view *view = &g_player_control_globals->entries[player->user_index];
				s_view_angles *angles = &view->angles;
				angles->yaw = (real)atan2(direction.j, direction.i);
				horizontal_length_squared = direction.i * direction.i;
				horizontal_length_squared += direction.j * direction.j;
				angles->pitch = (real)atan2(direction.k, sqrt(horizontal_length_squared));
				if (view->yaw < 0.0f)
					view->yaw += k_unit_full_turn;
			}

			// Copy platform motion only when both the target's root and the arriving unit are bipeds.
			if (((1 << relocation_header(target_object_index)->type) & k_object_biped_flag) &&
				((1 << relocation_header(player->unit_index)->type) & k_object_biped_flag))
			{
				vector3f velocity;
				if (object_get_platform_velocity(target_object_index, &velocity, false))
				{
					// Carry both ticks of contact history over to the arriving biped.
					s_biped_record *arriving = (s_biped_record *)relocation_object(player->unit_index);
					target = relocation_object(target_object_index);
					if ((bool)((target->rigid_body_flags >> (long)_was_carried_by_platform_bit) & 1))
						PLATFORM_FLAGS(arriving) |= (long)k_was_carried_by_platform;
					else
						PLATFORM_FLAGS(arriving) &= ~(long)k_was_carried_by_platform;
					if ((bool)((target->rigid_body_flags >> (long)_carried_by_platform_bit) & 1))
						PLATFORM_FLAGS(arriving) |= (long)k_carried_by_platform;
					else
						PLATFORM_FLAGS(arriving) &= ~(long)k_carried_by_platform;
					arriving->platform_index = target->platform_index;
					arriving->carrier_object_index = ((s_biped_record *)target)->carrier_object_index;
					arriving->settled_carrier_index = ((s_biped_record *)target)->settled_carrier_index;

					// Apply the platform velocity in Havok and wake the biped for a late update above the speed
					// threshold.
					long arriving_index = player->unit_index;
					object_store_velocities(arriving_index, &velocity, NULL, false);
					havok_object_set_velocity(arriving_index, &velocity, NULL, true);
					if (velocity.j * velocity.j + velocity.k * velocity.k + velocity.i * velocity.i > k_wake_speed_squared)
					{
						object_set_physics_at_rest(arriving_index, false);
						object_wake_with_parents(arriving_index);
						object_request_late_update(arriving_index);
					}
				}
			}
		}
		// players_late_update plays the effect at the unit's position at that time.
		if (play_effect)
			player->flags_word |= (long)k_player_teleport_effect;
	}
	else
	{
		// At the start of a level another teammate may still have room.
		PORT_RETURN_IF(target_object_index != NONE && !play_effect && player->is_initial_spawn && campaign_has_extra_players(), false);
		// Keep the unit after failed vehicle placement so the rider can exit and retry on foot.
		// The original gives the unit up here and then goes on without one.
		PORT_RETURN_IF(play_effect && unit->parent_index != NONE, false);
		player_reserve_unit_for_respawn(player_index, target_object_index);
	}
	return result;
}
