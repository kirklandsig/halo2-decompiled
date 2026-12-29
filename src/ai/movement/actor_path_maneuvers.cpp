// @flags /O2 /arch:SSE /Gr
/* Actors evade, jump, perch, take cover, climb and vault along a path. This file also chooses the
   unit's animation mode and requests single animations. The actor decides how to move.
   Its unit is the body that moves and looks for a supporting surface.
   Start at actor_choose_evasion_direction for dodges, actor_try_jump_to_point for jumps and
   actor_update_vertical_movement for climbs along a vertical surface.
   For vehicle steering, start at actor_has_reached_waypoint. Then see actor_get_path_speed_scale
   and actor_get_turn_adjustment. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "unit_request_ticks.h"
#include "object_markers.h"
#include "actor_path_settings.h"
#include "collision_result.h"
#include "ai_team_sides.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "ai_globals_definition.h"
#include "actor_datum.h"
#include "ai.h"
#include "unit_record.h"
#include "globals.h"
#include "actor_path_movement.h"
#include "object_tag_definitions.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "unit_requests.h"
#include "props.h"
#include "real_math_types.h"
#include "vector_magnitudes.h"
#include "sound_playback.h"
#include <string.h>
#include <math.h>
#include <float.h>
#include "path_sector_traces.h"
#include "vector2f_products.h"
#include "vector_products.h"
#include "vector_basis_and_quaternion.h"
#include "vector2f_normalize.h"

#include "actor_path_maneuvers.h"
#include "path_node_bindings.h"
#include "breakable_surface_groups.h"
#include "collision_bsp_queries.h"
#include "character_tag_accessors.h"
#include "path_transitions.h"
#include "unit_animation_layers.h"
#include "unit_animation_control.h"
#include "unit_actions.h"
#include "animation_state.h"
#include "unit_animation_access.h"
#include "projectiles.h"
#include "view_projection_and_weather.h"
#include "ai_path_locations.h"
#include "pathfinding_surfaces.h"
#include "object_attachment.h"
#include "clamped_arccosine.h"
#include "collision_queries.h"
#include "unit_object_type.h"
#include "firing_position_geometry.h"
#include "object_queries.h"
#include "value_limits.h"

enum
{
	// Evasion passes this query mask to collision_bsp_trace_segment without shifting it. The level collision
	// tree (BSP) reads bits 0 through 4 as its own test flags. With this mask it tests entry into solid space
	// but not exit. It skips surfaces with k_surface_shot_pass_through_flag.
	// It also skips crossings between two leaves marked for two-sided surfaces. Entry into solid
	// from either leaf can still count as a hit.
	k_evasion_bsp_mask = k_collision_path_clearance_mask,
	k_transition_memory_seconds = 5,
	k_lowest_jump_flag = 1,
	k_evasion_side_mask = _evade_left ^ _evade_right /* turns left into right and back */
};

// The variant of a perch request that selects the animations of _animation_perch_2. This file requests it
// after a jump to a perch and in a climb without a vertical surface.
enum { _perch_variant_2 = 2 };

// The string handle of the animation mode for a retreat.
enum
{
	_animation_mode_retreat = 0x4000089
};

#define k_minimum_steering_component 0.5f
#define k_velocity_alignment_bias 2.0f
#define k_velocity_alignment_scale 0.33333334f
#define k_turn_slowdown_radii 2.0f
#define k_turn_offset_scale 1.5f
#define k_random_side_bit 0x80000000
#define k_jump_retry_ratio 1.25f
#define k_jump_retry_margin 0.03f
#define k_pending_jump_speed_ratio 1.2f
#define k_minimum_upward_speed 1.2f
#define k_cover_distance_squared 0.5f /* about 0.7 units */
#define k_cover_facing_cosine 0.70710677f /* 45 degrees */
#define k_perch_request_distance 0.5f
#define k_default_vertical_exit_height 0.92f
#define k_unmeasured_path_distance k_real_max
#define k_waypoint_radius_scale 1.2f
#define k_turn_angle_scale 0.31830987f /* 1 / pi, so that a half turn counts as 1 */
#define k_climb_alignment 0.8660254f /* cosine of 30 degrees */
#define k_vault_alignment 0.95f /* cosine of about 18 degrees */
#define k_transition_reach_scale -1.3f /* negative, for an animation that starts at a negative X */
#define k_turn_minimum_radii 0.11f
#define k_turn_full_adjustment_radii 1.3f
#define k_turn_adjustment_span 1.1899999f /* from the minimum to the full adjustment */
#define k_following_gap 2.0f
#define k_inverse_following_gap 0.5f
#define k_direct_perch_distance_squared 12.25f /* 3.5 units */
#define k_direct_perch_forward_distance 1.2f
#define k_perch_clearance_squared 0.1f /* about 0.3 units */

// Returns true if a ground actor's dodge passes either clearance test along a horizontal unit vector.
// A clear trace across sectors (polygons of walkable ground) succeeds if it gives a sector index.
// With a positive vertical_distance, a clear horizontal crossing can also succeed if the
// downward trace hits any accepted surface, even a steep one. FLT_MAX skips the drop test.
// Only a clear fallback crossing sets has_clear_horizontal_trace to true, even if the drop fails.
// @retail 0x1f5110
bool actor_can_evade_along_direction(long actor_index, point2f const *direction, real distance,
	real vertical_distance, bool *has_clear_horizontal_trace, s_path_trace_result *trace)
{
	bool result = false;
	bool horizontal_trace_clear = false;
	s_actor_moving *actor = actor_moving_get(actor_index);
	if (!actor->is_flying)
	{
		s_structure_bsp_tag *structure = g_loaded_level_section;
		s_pathfinding_data *pathfinding = NULL;
		if (structure->pathfinding_count > 0)
			pathfinding = structure->pathfinding;
		actor_update_path_location(actor_index);
		vector3f horizontal = { direction->x, direction->y, 0.0f };

		// Try the walkable sectors first.
		if (pathfinding)
		{
			vector3f local;
			path_node_vector_from_world(actor->path_location.binding_index, &horizontal, &local);
			long sector = actor->sector_index;
			// Only the sector trace writes the caller's sector and edge indices.
			// They describe this test even if the fallback succeeds.
			if (!path_trace_sectors(pathfinding, &actor->path_location.point, sector,
				NONE, &local, distance, NULL, trace) && trace->sector_index != NONE)
			{
				result = true;
				goto done;
			}
		}

		// If the sector trace fails or is unavailable, check horizontal clearance and the drop at the far end.
		if (vertical_distance > 0.0f)
		{
			point3f origin;
			// The fallback starts halfway between the actor's position and head.
			point3f_midpoint(&actor->head_position, &actor->position, &origin);
			horizontal.i = direction->x * distance;
			horizontal.j = direction->y * distance;
			horizontal.k = 0.0f;
			s_bsp_trace_result hit;
			s_bsp3d *bsp = g_structure_collision_bsp;
			if (!collision_bsp_trace_segment(k_evasion_bsp_mask, bsp, &hit, FLT_MAX, 0, NULL, &origin, &horizontal))
			{
				result = true;
				horizontal_trace_clear = true;
				if (vertical_distance < FLT_MAX)
				{
					/* The volatile reads match the original's code. */
					point3f end = { *(real volatile *)&horizontal.i + origin.x,
						*(real volatile *)&horizontal.j + origin.y, horizontal.k + origin.z };
					vector3f down = { g_real_math_down3d->i * vertical_distance,
						g_real_math_down3d->j * vertical_distance, g_real_math_down3d->k * vertical_distance };
					if (!collision_bsp_trace_segment(k_evasion_bsp_mask, bsp, &hit, FLT_MAX, 0, NULL, &end, &down))
						result = false;
				}
			}
		}
	}
done:
	if (has_clear_horizontal_trace)
		*has_clear_horizontal_trace = horizontal_trace_clear;
	return result;
}

// Chooses a dodge relative to the unit vector heading and returns true if the actor can evade.
// evasion_direction supplies the requested direction and receives the chosen one or NONE on failure.
// Only _evade_either_side can skip both attempts. In that case has_clear_horizontal_trace
// stays untouched. Otherwise it describes the last attempt.
// @retail 0x1f5390
bool actor_choose_evasion_direction(point2f const *heading, long actor_index, real distance,
	short *evasion_direction, real vertical_distance, bool *has_clear_horizontal_trace, s_path_trace_result *trace)
{
	bool is_found = false;
	short attempts = 1;
	short selected = *evasion_direction;
	point2f direction;

	// Rotate the heading into the requested direction.
	switch (selected)
	{
	case _evade_left:
		direction.x = 0.0f - heading->y;
		direction.y = heading->x;
		break;
	case _evade_right:
		direction.x = heading->y;
		direction.y = 0.0f - heading->x;
		break;
	case _evade_forward:
		direction.x = heading->x;
		direction.y = heading->y;
		break;
	case _evade_back:
		direction.x = 0.0f - heading->x;
		direction.y = 0.0f - heading->y;
		break;
	case _evade_either_side:
		{
			s_actor_moving *actor = actor_moving_get(actor_index);
			attempts = 2;
			// The path vector can be the full offset to a waypoint or a direct movement order.
			// Its projection to the left of heading decides which side to try first.
			if (actor->is_moving)
			{
				vector2f left = { 0.0f - heading->y, heading->x };
				// The dot product takes the horizontal point as a vector.
				real side = dot_product2d((vector2f const *)&actor->path_direction.xy, &left);
				if (side > k_minimum_steering_component)
				{
					selected = _evade_left;
					direction.x = 0.0f - heading->y;
					direction.y = heading->x;
				}
				else if (side < -k_minimum_steering_component)
				{
					selected = _evade_right;
					direction.x = heading->y;
					direction.y = 0.0f - heading->x;
				}
				else
					// A projection from -0.5 through 0.5 rules out both dodges.
					attempts = 0;
			}
			else
			{
				// At rest, pick the first side at random.
				dword random_bits;
				dword *seed = &g_random_seeds->deterministic_seed;
				random_bits = *seed * k_random_multiplier + k_random_increment;
				*seed = random_bits;
				if ((random_bits & k_random_side_bit) > 0)
				{
					selected = _evade_left;
					direction.x = 0.0f - heading->y;
					direction.y = heading->x;
				}
				else
				{
					selected = _evade_right;
					direction.x = heading->y;
					direction.y = 0.0f - heading->x;
				}
			}
		}
		break;
	}

	// Only the two-sided search retries in the opposite direction.
	for (short attempt = 0; attempt < attempts; attempt++, selected ^= (long)k_evasion_side_mask)
	{
		if (actor_can_evade_along_direction(actor_index, &direction, distance, vertical_distance,
			has_clear_horizontal_trace, trace))
		{
			is_found = true;
			goto done;
		}
		direction.x = 0.0f - direction.x;
		direction.y = 0.0f - direction.y;
	}
done:
	*evasion_direction = is_found ? selected : NONE;
	return is_found;
}

// Returns the character's launch speed in world units per second. The jump height class in the movement
// settings selects it. A positive class uses the AI speed table or zero if the table is missing.
// Classes 7 and above use class 6 speed and set unrestricted.
// Without a positive class, bipeds use their definition and other units use 1.5.
// @retail 0x1f8050
real actor_get_jump_launch_speed(long actor_index, bool *unrestricted)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	// The movement view stops before the object type used for the biped fallback.
	s_object_common_datum *object = (s_object_common_datum *)moving_object_get(actor->unit_index);
	// The settings lookup returns the address of the movement record as a long.
	s_character_movement_view *movement_settings = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
	real result = k_default_jump_speed;
	if (unrestricted)
		*unrestricted = false;
	if (movement_settings && movement_settings->jump_height_class > 0)
	{
		short jump_class = movement_settings->jump_height_class;
		result = path_get_jump_speed((jump_class < k_jump_height_count ? jump_class : k_jump_height_count) - 1);
		if (unrestricted)
			*unrestricted = jump_class >= k_first_unrestricted_jump_class;
	}
	else if (object->object_type == _object_kind_biped)
	{
		result = ((s_biped_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes)->biped.jump_velocity;
	}
	return result;
}

// Consume the launch velocity saved by biped steering and always return true to allow takeoff.
// On foot the saved velocity replaces the biped's own takeoff velocity.
// Without a saved velocity or in a vehicle, leave velocity_out unchanged.
// @retail 0x1f5560
bool actor_apply_jump_velocity(long actor_index, vector3f *velocity_out, bool preparing_jump_or_rising)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->vehicle_index == NONE && actor->has_jump_velocity)
		vector3f_assign(velocity_out, actor->jump_direction_x * actor->launch_horizontal_speed,
			actor->jump_direction_y * actor->launch_horizontal_speed, actor->launch_vertical_speed);
	actor->has_jump_velocity = false;
	return true;
}

// Replaces the one obstacle that path searches skip when classifying possible moves.
// The five-second timer starts over. Removing the object clears the memory early.
// @retail 0x1f9450
void actor_remember_transition_object(long actor_index, long object_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);

	actor->transition_object_index = object_index;
	actor->transition_memory_ticks = g_game_time_globals->ticks_per_second * k_transition_memory_seconds;
}

// Request a single animation on foot and return true if the unit accepts it.
// The optional facing holds the two horizontal components as 32-bit values.
// Dives and surprise reactions request a blend of 0.1 seconds. All others request 0.2 seconds.
// Actors in vehicles return false.
// @retail 0x1f57f0
bool actor_request_animation(long actor_index, long animation, long const *facing)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	if (actor->vehicle_index == NONE)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_play_impulse;
		request.animation_impulse.animation = animation;
		if (facing)
		{
			request.animation_impulse.facing_bits[0] = facing[0];
			request.animation_impulse.facing_bits[1] = facing[1];
			request.animation_impulse.has_impulse_facing = true;
		}

		switch (animation)
		{
		case _animation_dive_back:
		case _animation_dive_left:
		case _animation_dive_forward:
		case _animation_dive_right:
		case _animation_surprise_rear:
		case _animation_surprise_front:
			request.animation_impulse.mode = _impulse_blend_short;
			break;
		default:
			request.animation_impulse.mode = _impulse_blend_long;
			break;
		}

		result = unit_request_dispatch(actor->unit_index, &request);
	}

	return result;
}

// The fields of a biped that actor_get_support_probe_direction reads.
// tracked_position holds a position only under animation control. Flight and lunges keep timers there.
// Walking stores platform velocity there. Fallen physics stores the ground normal.
struct s_support_probe_biped
{
	byte unknown000[0x70];
	vector3f forward;
	byte unknown07c[0xaa - 0x7c];
	byte object_type;
	byte unknown0ab[0x344 - 0xab];
	short actions_size;
	short actions_offset;
	byte unknown348[0x3dc - 0x348];
	byte physics_mode;
	byte unknown3dd[0x3ec - 0x3dd];
	point3f tracked_position;
};

CHECK_OFFSET(s_support_probe_biped, actions_size, offsetof(s_unit_record, actions_size));
CHECK_OFFSET(s_support_probe_biped, actions_offset, 0x346);
CHECK_OFFSET(s_support_probe_biped, physics_mode, 0x3dc);
CHECK_OFFSET(s_support_probe_biped, tracked_position, 0x3ec);

/* Local values of actor_get_support_probe_direction. The pose and the mode of the base animation
   decide between aiming backward and aiming toward a perch. target is the perch in world space.
   action_name is filled but never read. */
struct s_support_probe_values
{
	short pose_mode;
	long mode_name;
	long action_name;
	point3f target;
};

// Return the biped's current pose for the support probe.
static inline short support_probe_get_pose(s_support_probe_biped *unit)
{
	return UNIT_ACTIONS_GET(unit)->pose_mode;
}

// Chooses the direction to probe for a supporting surface and returns true if the biped should use it.
// Cover and peek take precedence and return false. In these poses ordinary animation physics
// supplies the tracked position and a downward direction. On false the biped chooses its own
// direction and can start the probe 0.05 units above its last ground hit.
// In other poses the probe aims backward for vertical animation physics, a perch pose or
// vertical animation mode. Otherwise an airborne biped can aim at an unexpired perch
// target if the offset is long enough to normalize.
// @retail 0x1f55e0
bool actor_get_support_probe_direction(long actor_index, point3f *point, vector3f *direction)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	// The object header points to the unit bytes. The lookup stays expanded to match the original's code.
	s_support_probe_biped *unit = (s_support_probe_biped *)((s_object_header_view *)g_object_headers->data)[actor->unit_index & k_object_pool_index_mask].object;
	bool result = false;

	if (unit->object_type == _object_kind_biped)
	{
		s_support_probe_values values;

		values.pose_mode = support_probe_get_pose(unit);

		if (values.pose_mode == _unit_pose_cover || values.pose_mode == _unit_pose_peek)
		{
			if (unit->physics_mode == _biped_physics_animation)
			{
				// Keep the interior pointer and its null test for the original compiler.
				point3f *position = &unit->tracked_position;

				if (position)
				{
					*point = *position;
					*direction = *g_real_math_down3d;
				}
			}
		}
		else
		{
			unit_animation_get_current_names(actor->unit_index, &values.mode_name, &values.action_name);
			if (unit->physics_mode == _biped_physics_vertical_animation || values.pose_mode == _unit_pose_perch ||
				values.mode_name == _animation_mode_vertical)
			{
				direction->i = unit->forward.i * -1.0f;
				direction->j = unit->forward.j * -1.0f;
				direction->k = unit->forward.k * -1.0f;
				result = true;
			}
			else if (actor->is_airborne && g_game_time_globals->game_time < actor->perch_expiration_time)
			{
				path_point_get_world_position(&actor->perch_target, &values.target);
				direction->i = values.target.x - actor->position.x;
				direction->j = values.target.y - actor->position.y;
				direction->k = values.target.z - actor->position.z;
				if (vector3f_normalize_get_length(direction) > 0.0f)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

// Request a peek near the cover point and return true if the unit accepts it.
// With face_prop, the actor needs a current reference to a tracked object or swarm (a prop).
// Only the horizontal direction to the prop is normalized. Its dot product with facing
// must reach cos(45 degrees), so the angle test assumes a unit facing.
// The facing comes last to match the original's code.
// @retail 0x1f4f40
bool actor_request_cover_pose(long actor_index, short cover_mode, s_path_node_position const *point, bool face_prop, vector3f const *facing)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	long unit_index = actor->unit_index;
	if (!unit_animation_blocks_new_action(unit_index))
	{
		point3f target;
		vector3f offset;

		path_point_get_world_position(point, &target);
		vector3d_from_points3d(&target, &actor->position, &offset);
		if (!(length_sq3f(&offset) > k_cover_distance_squared))
		{
			if (face_prop)
			{
				point3f const *prop_position = &prop_observation_get_from_ref(prop_ref_get(actor->current_target_prop_ref_index))->position;
				vector3f direction;

				vector3d_from_points3d(&actor->position, prop_position, &direction);
				direction.k = 0.0f;
				if (!(vector3f_normalize_get_length(&direction) > 0.0f) || dot3f(facing, &direction) < k_cover_facing_cosine)
					goto done;
			}

			{
				s_unit_request request;

				request.type = _unit_request_peek_from_cover;
				request.cover_pose.point = target;
				request.cover_pose.facing = *facing;
				request.cover_pose.cover_mode = cover_mode;
				result = unit_request_dispatch(actor->unit_index, &request);
			}
		}
	}

done:
	return result;
}

// Returns the distance between two points in world units, like distance3d in real_math_types.h.
// This copy stands inline in actor_approach_perch.
static inline real point_distance3d(point3f const *start, point3f const *end)
{
	vector3f offset;

	offset.i = end->x - start->x;
	offset.j = end->y - start->y;
	offset.k = end->z - start->z;
	return (real)sqrt(offset.k * offset.k + offset.j * offset.j + offset.i * offset.i);
}

// Steer toward the perch target saved before a jump and request the perch pose once the actor is close.
// Return true while the perch target is current and the unit is free to approach it.
// Steering changes facing and movement_axis only if the offset normalizes.
// The actor requests the pose at less than half a unit even if steering left both outputs alone.
// Acceptance ends the approach. A rejected request still returns true this tick.
// @retail 0x1f58c0
bool actor_approach_perch(long actor_index, vector3f *facing, short *movement_axis)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;

	long unit_index = actor->unit_index;
	if (!unit_animation_blocks_new_action(unit_index) && g_game_time_globals->game_time < actor->perch_expiration_time)
	{
		point3f target;
		vector3f direction;

		result = true;
		path_point_get_world_position(&actor->perch_target, &target);
		vector3d_from_points3d(&actor->position, &target, &direction);
		if (vector3f_normalize_get_length(&direction) > 0.0f)
		{
			*facing = direction;
			*movement_axis = _movement_axis_forward;
			actor->can_turn_freely = false;
		}

		if (point_distance3d(&actor->position, &target) < k_perch_request_distance)
		{
			s_unit_request request;

			request.type = _unit_request_perch_pose;
			request.perch_pose.animation_variant = _perch_variant_2;
			request.perch_pose.point = target;
			if (!path_node_vector_to_world(actor->perch_target.binding_index, &actor->perch_normal, &request.perch_pose.facing))
				request.perch_pose.facing = actor->perch_normal;
			if (unit_request_dispatch(actor->unit_index, &request))
				actor->perch_expiration_time = NONE;
		}
	}

	return result;
}

// Returns true if the actor is on foot and the unit finds the named base action or an
// overlay, an animation layered over the base action.
// Starting the animation is a separate request that can still fail.
// @retail 0x1f57a0
bool actor_can_play_animation(long actor_index, long name)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	// The animation name stays on the stack to match the original's code.
	long const *name_reference = &name;

	if (actor->vehicle_index == NONE)
	{
		// This output enables a second search in the default mode only from _animation_mode_after_script.
		// Intermediate activity also selects that mode.
		bool use_default_mode;
		result = unit_action_has_animation(actor->unit_index, &use_default_mode, *name_reference);
	}
	return result;
}

// Returns the climb exit height from the negative starting Z of the exit animation
// or the vertical idle animation if the exit is missing. Without either it returns 0.92.
// @retail 0x1f5a60
real actor_get_vertical_exit_height(long unit_index)
{
	real result = k_default_vertical_exit_height;
	transform4x3f matrix;

	// For the starting pose, lookup flag 1 is unused. Flag 2 lets the search fall back to idle.
	if (unit_animation_get_start_matrix(unit_index, _animation_mode_vertical, _animation_exit_vertical,
		k_animation_set_is_unused_flag | k_animation_set_tries_default_set_flag, &matrix, false))
		result = 0.0f - matrix.position.z;
	return result;
}

// Checks whether the unit has an idle animation in the given mode.
// @retail 0x1f5ef0
bool actor_has_animation_mode(long actor_index, long mode)
{
	bool result = false;
	s_actor_moving *actor = actor_moving_get(actor_index);

	if (actor->unit_index != NONE)
		result = unit_animation_has_action(actor->unit_index, mode, _animation_idle);
	return result;
}

// Chooses the unit's animation mode, taking a requested mode before the actor's flags, pursuit and activity.
// In aggressive pursuit the handle _animation_flinch serves as a mode. The actor uses it if it is
// already the current mode or if the unit has an idle animation for it.
// Stationary enemies of the player team fall back to the default stance in retreat.
// @retail 0x1f5f30
long actor_choose_animation_mode(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	long result;

	if (actor->requested_animation_mode != NONE)
		result = actor->requested_animation_mode;
	else
	{
		result = _animation_mode_default;
		if (actor->animation_mode_flags[_actor_mode_request_skip_idle_turn])
			result = _unit_mode_skip_idle_turn;
		else if (actor->animation_mode_flags[_actor_mode_request_retreat])
			result = _animation_mode_retreat;
		else if (actor->is_pursuing_aggressively &&
			(actor->animation_mode == _animation_flinch || actor_has_animation_mode(actor_index, _animation_flinch)))
			result = _animation_flinch;
		else
		{
			switch (actor->activity_mode)
			{
			case _activity_low:
				result = _unit_mode_ignores_facing;
				break;
			case _activity_default_stance:
				break;
			case _activity_intermediate:
				result = _animation_mode_after_script;
				break;
			case _activity_alert:
				result = _animation_mode_default;
				break;
			case _activity_retreat:
				result = _animation_mode_retreat;
				break;
			}
		}
	}
	if (result == _animation_mode_retreat && !actor->is_moving && actor->team != k_ai_player_team && team_is_enemy(actor->team, k_ai_player_team))
		result = _animation_mode_default;
	return result;
}

// The actor's stored route, which starts at s_actor_view::has_valid_path.
// actor_build_direct_perch_path writes a route of one step here. actor_has_reached_waypoint reads the route.
// s_flight_path_result and s_path_result_view are other views of the same bytes. Unlike them,
// this view writes both the count and index as Booleans.
struct s_actor_route_view
{
	bool has_valid_path;
	byte unknown01[3];
	s_path_node_position path_destination;
	long path_destination_sector_index;
	real path_destination_gap;
	s_path_node_position path_start;
	bool is_path_complete;
	bool path_count;
	union { bool path_index_as_bool; char path_index; };
	byte unknown2f;
	s_actor_point_entry path_entries[k_actor_path_step_count];
	long blocking_object_index;
	short obstacle_action;
	bool is_goal_obstructed;
	byte pad_a7;
	s_path_link_exclusions link_exclusions; /* Links saved for another search. */
};

CHECK_OFFSET(s_actor_route_view, path_start, 0x1c);
CHECK_OFFSET(s_actor_route_view, path_entries, 0x30);
CHECK_OFFSET(s_actor_route_view, blocking_object_index, 0xa0);
CHECK_OFFSET(s_actor_route_view, is_goal_obstructed, 0xa6);
CHECK_OFFSET(s_actor_route_view, link_exclusions, 0xa8);
CHECK_SIZE(s_actor_route_view, 0xc4);

// Return true if the firing position exists and write a one-step path straight to it in route.
// This bypasses the path search. Unless reference is g_firing_position_none, its zone or
// dynamic set must exist. A missing position returns false and leaves route unchanged.
// @retail 0x1f9490
bool actor_build_direct_perch_path(long actor_index, s_reference reference, s_actor_route_view *route)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_firing_position_definition_view *target = firing_position_resolve_reference(reference);
	bool result = false;

	if (target)
	{
		actor_update_path_location(actor_index);
		// A direct route also clears any obstruction at the goal and links saved for retries.
		memset(route, 0, sizeof(*route));
		route->path_start = actor->path_location;
		// The path point includes the firing position flags in its last two bytes.
		route->path_destination = target->point;
		route->path_destination_sector_index = target->sector_index;
		route->path_destination_gap = 0.0f;
		route->is_path_complete = true;
		route->path_count = true;
		route->path_index_as_bool = false;
		route->path_entries[0].unused_step_value = 0;
		route->path_entries[0].link_index = NONE;
		route->path_entries[0].point = target->point;
		route->path_entries[0].sector_index = target->sector_index;
		route->path_entries[0].type = _pathfinding_link_perch_jump;
		route->blocking_object_index = NONE;
		route->obstacle_action = NONE;
		route->has_valid_path = true;
		result = true;
	}
	return result;
}

// Return true if the actor reaches the waypoint and report whether it is the last one.
// At an intermediate point the segments to it and from it must both be long enough to normalize.
// The distance left along the incoming segment must be less than 1.2 times the cull radius
// from the object's definition.
// The last point uses the arrival radius. A scripted move can add a pass direction, which leads from
// the goal toward a second point. The distance left along it then has the same limit of 1.2 cull radii.
// Read direction_out only when direction_valid_out is true. It gives the outgoing heading or final facing.
// Direct movement reports a last point but never reports arrival here.
// @retail 0x1f9760
bool actor_has_reached_waypoint(long actor_index, long object_index, point3f const *point, real distance,
	bool *last_out, bool *direction_valid_out, vector3f *direction_out)
{
	bool reached = false;
	s_actor_view *actor = actor_get(actor_index);
	s_object_definition const *definition = (s_object_definition const *)g_tag_instances[moving_object_get(object_index)->tag_index & k_tag_index_mask].bytes;
	// The route record begins at the validity flag and gives path_start its type.
	// The actor view stores the start and completion flag together as bytes.
	s_actor_route_view *route = (s_actor_route_view *)&actor->has_valid_path;
	char count = actor->path_count;
	char index = actor->path_index;
	bool last = index + 1 >= count;
	bool direction_valid = false;
	vector3f direction;
	vector3f approach;
	vector3f const *projection_direction = NULL;

	// Find the outgoing direction, using the goal facing at the last point.
	if (actor->has_direct_movement)
	{
		direction_valid = false;
		last = true;
	}
	else if (!last)
	{
		// This form stands to match the original's code.
		s_path_node_position *next = &route->path_entries[route->path_index + 1].point;
		path_point_vector_between(&route->path_entries[route->path_index].point, next, &direction);
		if (vector3f_normalize_get_length(&direction) > k_real_math_minimum_length)
			direction_valid = true;
	}
	else
	{
		if (actor->has_facing_override || actor->has_pass_direction)
		{
			direction = actor->goal_facing;
			if (vector3f_normalize_get_length(&direction) != 0.0f)
				direction_valid = true;
		}
		if (actor_get_arrival_radius(actor_index) > distance)
			reached = true;
	}

	// At intermediate points measure progress along the incoming segment.
	if (!last)
	{
		if (direction_valid)
		{
			s_path_node_position *previous = actor->path_index > 0 ?
				&actor->path_entries[actor->path_index - 1].point : &route->path_start;
			path_point_vector_between(previous, &actor->path_entries[actor->path_index].point, &approach);
			if (vector3f_normalize_get_length(&approach) > 0.0f)
				projection_direction = &approach;
		}
	}
	else if (!reached && direction_valid && actor->has_pass_direction)
		projection_direction = &direction;
	if (projection_direction)
	{
		// The dot products take both positions as vectors. The object is in world space.
		// The waypoint keeps its stored coordinates, even when relative to a node on a moving object.
		vector3f const *object_position_vector = (vector3f const *)point;
		real remaining = dot3f(projection_direction, (vector3f *)&actor->path_entries[actor->path_index].point.point) -
			dot3f(object_position_vector, projection_direction);
		if (remaining < definition->cull_radius * k_waypoint_radius_scale)
			reached = true;
	}
	*last_out = last;
	/* A pass direction alone does not supply a final facing. */
	if (last && !actor->has_facing_override)
		*direction_valid_out = false;
	else
	{
		*direction_valid_out = direction_valid;
		*direction_out = direction;
	}
	return reached;
}

// Returns true if the character can jump from origin to target at its launch speed. An unrestricted jumper always can.
// The solver for thrown and fired objects decides for the others. It may find an arc or a straight aim.
// @retail 0x1f8100
bool actor_can_jump_to_point(long actor_index, point3f const *origin, point3f const *target)
{
	bool unrestricted;
	real speed = actor_get_jump_launch_speed(actor_index, &unrestricted);
	if (unrestricted)
		return true;
	vector3f direction;
	return projectile_solve_ballistic_arc(speed, 1.0f, origin, target, NULL, NULL, NULL, false, &direction,
		NULL, NULL, NULL, NULL, NULL);
}

/* Solves a jump from the actor's position to target and starts it. A perched unit gets a leap request.
   Otherwise the actor saves the launch direction and both speeds for biped steering, unless the
   lowest jump bit or a low speed leaves takeoff to normal movement.
   minimum_speed receives the lowest speed that reaches the target.
   Returns true if the solver succeeds on either attempt and any perched unit accepts the leap.
   A failed solve still writes a fallback direction. Straight aim counts as success
   but leaves minimum_speed and both speed components untouched. */
static __forceinline bool actor_try_ballistic_launch(s_actor_view *actor, point3f const *target, real speed, bool force,
	bool uses_lowest_jump, real *minimum_speed)
{
	vector3f direction;
	real vertical;
	real horizontal;
	real chosen_speed = speed;
	// The first solve asks for the high arc. Passing minimum_speed by address matches the original's code.
	bool result = projectile_solve_ballistic_arc(speed, 1.0f, &actor->position, target, minimum_speed, NULL, NULL, true,
		&direction, NULL, NULL, NULL, &vertical, &horizontal);

	// The retry uses minimum speed plus 0.03 if forced or if the minimum is below 1.25 times the initial speed.
	// Even a failed retry replaces the direction. Only success selects the new speed and components.
	if (force || speed * k_jump_retry_ratio > *minimum_speed)
	{
		real retry_speed = *minimum_speed + k_jump_retry_margin;
		real retry_vertical;
		real retry_horizontal;
		if (projectile_solve_ballistic_arc(retry_speed, 1.0f, &actor->position, target, minimum_speed, NULL, NULL, true,
			&direction, NULL, NULL, NULL, &retry_vertical, &retry_horizontal))
		{
			result = true;
			horizontal = retry_horizontal;
			vertical = retry_vertical;
			chosen_speed = retry_speed;
		}
	}

	// A perched unit leaves its pose through the action system.
	if (result)
	{
		// The unit view gives the offset of the action block that the object view omits.
		s_unit_record *unit = (s_unit_record *)object_get(actor->unit_index);
		if (UNIT_ACTIONS_GET(unit)->pose_mode == _unit_pose_perch)
		{
			s_unit_request request;
			request.type = _unit_request_leap_from_pose;
			request.leap.target = *target;
			return unit_request_dispatch(actor->unit_index, &request);
		}
		// The lowest jump bit leaves takeoff to normal movement at any speed.
		if (!uses_lowest_jump)
		{
			// Normal movement also handles speeds up to 1.2 times the first table entry.
			real base_speed = 0.0f;
			s_tag_header_globals *globals = g_globals_tag;
			if (globals && globals->ai_globals_count > 0)
				base_speed = globals->ai_globals->jump_speeds[0];
			if (base_speed * k_pending_jump_speed_ratio >= chosen_speed)
				return result;
			actor->has_pending_jump = true;
			actor->has_jump_direction = true;
			actor->horizontal_jump_speed = horizontal;
			actor->vertical_jump_speed = vertical > k_minimum_upward_speed ? vertical : k_minimum_upward_speed;

			// Fall back to the actor's horizontal heading, then to default forward.
			direction.k = 0.0f;
			if (normalize2d(&direction.xy) > 0.0f)
			{
				actor->jump_direction = direction.xy;
			}
			else
			{
				vector3f facing = actor->forward;
				if (facing.k != 0.0f)
				{
					facing.k = 0.0f;
					if (normalize2d(&facing.xy) <= 0.0f)
						facing = *g_real_math_forward3d;
				}
				actor->jump_direction = facing.xy;
			}
			return result;
		}
	}
	return result;
}

// Tries a jump and returns true if the solver succeeds and any perched unit accepts the leap.
// A fallback direction alone is insufficient. Without a mask the solver starts at the
// character's speed. A mask requires movement settings and must pass the tests below.
// @retail 0x1f8160
bool actor_try_jump_to_point(long actor_index, signed char const *jump_mask, point3f const *target, bool force)
{
	s_actor_view *actor = actor_get(actor_index);
	real minimum_speed = 0.0f;
	bool unrestricted = false;
	bool valid = false;
	bool uses_lowest_jump = false;
	real speed = actor_get_jump_launch_speed(actor_index, &unrestricted);
	if (!jump_mask)
		valid = true;
	else
	{
		s_character_movement_view *movement_settings = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
		if (movement_settings)
		{
			short speed_index = (movement_settings->jump_height_class < k_jump_height_count ? movement_settings->jump_height_class : k_jump_height_count) - 1;
			if (force)
			{
				// Any nonzero mask qualifies, even without a jump class. A positive class
				// also qualifies with an empty mask. Force keeps the character's speed.
				if ((short)(((1 << (speed_index + 1)) - 1) | *jump_mask))
				{
					uses_lowest_jump = (*jump_mask & k_lowest_jump_flag) != 0;
					valid = true;
				}
			}
			else
			{
				// Only the six height bits count. The lowest selects the initial speed,
				// capped at the character's class. No class or no table gives zero.
				for (short i = 0; i < k_jump_height_count; i++)
				{
					if (*jump_mask & (1 << i))
					{
						if (i <= speed_index)
							speed_index = i;
						real selected_speed = 0.0f;
						// The speed table lookup stays expanded to match the original's code.
						s_tag_header_globals *globals = g_globals_tag;
						if (speed_index >= 0 && speed_index < k_jump_height_count && globals && globals->ai_globals_count > 0)
							selected_speed = globals->ai_globals->jump_speeds[speed_index];
						speed = selected_speed;
						uses_lowest_jump = i == 0;
						valid = true;
						break;
					}
				}
			}
		}
	}
	// Unrestricted jumpers force a retry at minimum speed plus 0.03 only after mask and speed selection.
	if (unrestricted)
		force = true;
	if (valid)
		valid = actor_try_ballistic_launch(actor, target, speed, force, uses_lowest_jump, &minimum_speed);
	return valid;
}

// Set the facing and movement for a climb and update the caller's waypoint flag.
// The caller passes the actor's own waypoint flag. If already set, it skips pose requests and movement.
// A rejected exit request still counts as reaching the waypoint.
// A perch request leaves the flag unchanged. The unit can still move up or down this tick.
// @retail 0x1f5ab0
void __stdcall actor_update_vertical_movement(long actor_index, vector3f const *path_direction,
	vector3f *facing_out, short *movement_axis_out, vector3f *movement_out, bool *has_reached_waypoint)
{
	s_actor_view *actor = actor_get(actor_index);
	real distance = k_unmeasured_path_distance;
	s_actor_point_entry *entry = NULL;
	s_pathfinding_link *link = NULL;
	vector3f movement;
	vector3f facing = actor->forward;
	movement = *g_real_math_zero_vector3d;
	actor->can_turn_freely_byte = false;

	// Distance uses the actor's horizontal position and, when available, the height of the unit's root node.
	point3f position = actor->position;
	if (actor->unit_index != NONE)
	{
		s_slot_object_view *unit = object_get(actor->unit_index);
		// The first matrix in the object block belongs to the root. The lookup
		// stays expanded to preserve inlining.
		position.z = ((transform4x3f *)((byte *)unit + unit->node_matrices_offset))->position.z;
	}
	// Another name for the actor's field, which is read again at each use.
	long const &unit_index = actor->unit_index;
	if (actor->moving_flag && !actor->reached_waypoint_flag && actor->signed_path_index >= 0 &&
		actor->signed_path_index < actor->signed_path_count)
	{
		// Find the link that leads to this waypoint.
		if (actor_is_following_path(actor_index))
		{
			// This is &actor->path_entries[actor->signed_path_index].
			// Keep the signed byte stride here for the compiler.
			entry = (s_actor_point_entry *)((byte *)actor->path_entries +
				actor->signed_path_index * (long)sizeof(s_actor_point_entry));
			long link_index = entry->link_index;
			if (link_index != NONE)
				link = &pathfinding_get_current_block()->links[link_index];
			distance = path_point_world_distance(&entry->point, &position);
		}

		// Face along the link's direction or retain the unit's heading.
		vector3f direction = *path_direction;
		if (vector3f_normalize_get_length(&direction) == 0.0f)
			direction = *g_real_math_up3d;
		if (link)
		{
			// The second vertex supplies a direction in the table of points.
			facing = ((vector3f *)pathfinding_get_current_block()->vertices)[link->second_vertex];
			facing.k = 0.0f;
			if (vector3f_normalize_get_length(&facing) == 0.0f)
			{
				facing = actor->forward;
				facing.k = 0.0f;
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					facing = *g_real_math_forward3d;
			}
		}
		else
		{
			object_get_facing_in_world(unit_index, &facing, NULL);
			facing.k = 0.0f;
			if (vector3f_normalize_get_length(&facing) == 0.0f)
			{
				facing = actor->forward;
				facing.k = 0.0f;
				if (vector3f_normalize_get_length(&facing) == 0.0f)
					facing = *g_real_math_forward3d;
			}
		}

		// Only a vertical exit within animation reach prompts an exit request.
		// Arrival within the usual radius also ends the climb without a request.
		if (actor->moving_flag)
		{
			if (link && link->type == _pathfinding_link_vertical)
			{
				if (link->vertical_mode == _vertical_exit && actor_get_vertical_exit_height(unit_index) > distance)
				{
					point3f target;
					path_point_get_world_position(&entry->point, &target);
					s_unit_request request;
					request.type = _unit_request_exit_vertical;
					request.exit_vertical.point = target;
					request.exit_vertical.facing = facing;
					unit_request_dispatch(unit_index, &request);
					*has_reached_waypoint = true;
					goto done;
				}
				if (actor_get_arrival_radius(actor_index) > distance)
				{
					*has_reached_waypoint = true;
					goto done;
				}
			}
			else
			{
				// Without a vertical link the actor requests a perch at its horizontal position
				// and the unit's root node height when available.
				s_unit_request request;
				request.type = _unit_request_perch_pose;
				request.perch_pose.animation_variant = _perch_variant_2;
				request.perch_pose.point = position;
				request.perch_pose.facing = facing;
				unit_request_dispatch(unit_index, &request);
			}
		}

		// Use only the vertical component until the waypoint is reached.
		if (!*has_reached_waypoint)
		{
			if (direction.k > 0.0f)
			{
				movement.j = movement.i = 0.0f;
				movement.k = 1.0f;
			}
			else if (direction.k < 0.0f)
			{
				movement.j = movement.i = 0.0f;
				movement.k = -1.0f;
			}
		}
	}
done:
	if (facing_out)
		*facing_out = facing;
	if (movement_axis_out)
		*movement_axis_out = _movement_axis_forward;
	if (movement_out)
		*movement_out = movement;
}

/* Return the path speed multiplier for a vehicle or flying unit.
   Apply the goal and velocity scales to the smallest limit from facing, turning,
   approach and following. ignore_facing skips the facing limit and velocity scale.
   The turn still depends on current facing and following still uses relative velocity. */
// @retail 0x1f9e70
real actor_get_path_speed_scale(long actor_index, long object_index, point2f const *position,
	vector2f const *path_direction, vector2f const *requested_facing, vector2f const *current_facing,
	vector2f const *next_direction, real waypoint_distance, bool ignore_facing)
{
	s_actor_view *actor = actor_get(actor_index);
	/* The two actor lookups match the original's code. */
	s_actor_moving *moving = actor_moving_get(actor_index);
	s_slot_object_view *object = object_get(object_index);
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index, object->tag_index);
	real speed_scale;
	real facing_scale = 1.0f;
	real turning_scale = 1.0f;
	real velocity_scale = 1.0f;
	real following_scale = 1.0f;

	// Scale the requested speed by alignment with the desired direction.
	speed_scale = actor->speed_scale != 0.0f ? actor->speed_scale : 1.0f;
	if (!ignore_facing)
	{
		real minimum = settings->minimum_facing_scale;
		real dot = requested_facing->j * current_facing->j + requested_facing->i * current_facing->i;
		if (dot < 0.0f)
			dot = 0.0f;
		facing_scale = (1.0f - minimum) * dot + minimum;
		vector2f velocity;
		velocity.xy = object->velocity.xy;
		planar_normalize(&velocity);
		// Opposing velocity gives one third speed, aligned velocity gives full speed.
		velocity_scale = (dot_product2d_stepwise(current_facing, &velocity) + k_velocity_alignment_bias) * k_velocity_alignment_scale;
	}

	// Start slowing for turns at twice the approach radius.
	real radius = settings->slowdown_radius;
	if (next_direction && radius * k_turn_slowdown_radii > waypoint_distance)
	{
		real minimum = settings->minimum_turn_scale;
		real angle = arccosine_clamped((real)CLAMP_TO_RANGE(current_facing->j * next_direction->j +
			current_facing->i * next_direction->i, -1.0, 1.0)) * k_turn_angle_scale;
		real fraction = 1.0f - (angle > 1.0f ? 1.0f : angle);
		real scale = (1.0f - minimum) * fraction * fraction + minimum;
		turning_scale = (1.0f - scale) * waypoint_distance / (radius * k_turn_slowdown_radii) + scale;
	}

	// An ordinary approach slows toward the configured minimum. A pass-through goal
	// uses its requested speed instead, with zero leaving the multiplier at one.
	real approach_scale = 1.0f;
	if (!moving->can_pass_through)
	{
		real x = actor->path_destination.point.x - position->x;
		real y = actor->path_destination.point.y - position->y;
		real remaining = (real)sqrt(y * y + x * x);
		if (radius > remaining)
		{
			real minimum = settings->minimum_approach_scale;
			approach_scale = (1.0f - minimum) / radius * remaining + minimum;
		}
	}
	else if (actor->pass_through_speed != 0.0f)
	{
		real x = actor->path_destination.point.x - position->x;
		real y = actor->path_destination.point.y - position->y;
		real remaining = (real)sqrt(y * y + x * x);
		if (radius > remaining)
		{
			real minimum = actor->pass_through_speed / speed_scale;
			approach_scale = (1.0f - minimum) / radius * remaining + minimum;
		}
	}

	// A friendly vehicle marked as the blocker can limit speed even when it is behind the actor.
	if (moving->has_valid_path && moving->route_status == k_route_following && actor->obstacle_action == _obstacle_friendly_vehicle &&
		actor->blocking_object_index != NONE)
	{
		s_slot_object_view *other = object_get(actor->blocking_object_index);
		real x = object->bounds_center.x - other->bounds_center.x;
		real y = object->bounds_center.y - other->bounds_center.y;
		real z = object->bounds_center.z - other->bounds_center.z;
		real gap = (real)sqrt(z * z + y * y + x * x) - (other->bounds_radius + settings->clearance_radius);
		if (!(gap > 0.0f))
			gap = 0.0f;
		if (settings->slowdown_radius > gap)
		{
			// Closing speed compares horizontal velocities along the path. The dot product takes
			// a vector2f, while velocity.xy is a point2f.
			real closing = dot_product2d((vector2f const *)&object->velocity.xy, path_direction) -
				dot_product2d(path_direction, (vector2f const *)&other->velocity.xy);
			if (closing > 0.0f)
			{
				real fraction = (settings->slowdown_radius - gap) / settings->slowdown_radius;
				fraction = fraction < 0.0f ? 0.0f : fraction > 1.0f ? 1.0f : fraction;
				following_scale = (real)pow(1.0f - fraction, closing * 0.5f);
			}
			if (gap < k_following_gap)
			{
				real limit = 1.0f - (k_following_gap - gap) * k_inverse_following_gap;
				if (following_scale > limit)
					following_scale = limit;
			}
		}
	}
	real scale = MIN(facing_scale, MIN(turning_scale, approach_scale));
	scale = MIN(scale, following_scale) * velocity_scale;
	return scale * speed_scale;
}

/* Takes the actor over the obstacle in its way by a climb or a vault, or turns it in place toward the marker first.
   Returns true if the actor turns or attempts the move, even on failure.
   A marker is a named place on the obstacle's model. A missing marker or animation,
   unsupported action or poor approach angle zeros movement_out and records the obstacle.
   Every attempt records the obstacle too, even when the height rules out the move.
   Recording the obstacle starts a five-second timer.
   Turning alone or failing the reach test saves nothing. */
// @retail 0x1f7c70
bool __stdcall actor_try_obstacle_transition(long actor_index, short obstacle_action, bool allow_jump, vector3f *direction_out, short *movement_axis_out, vector3f *movement_out)
{
	s_actor_view *actor = actor_get(actor_index);
	long object_index = actor->blocking_object_index;
	bool result = false;
	s_character_movement_view *movement_settings = (s_character_movement_view *)character_movement_settings_get(actor->character_index);
	bool failed = false;
	transform4x3f animation;
	s_object_marker marker;
	point3f target;
	real minimum_alignment;

	// The search ranks upright markers by distance. Vaults also favor a head-on approach.
	// The animation's starting position gives the reach for the chosen target below.
	switch (obstacle_action)
	{
	case _obstacle_climb:
		if (!unit_animation_get_start_matrix(actor->unit_index, _animation_climb, _animation_enter,
			k_animation_set_is_unused_flag | k_animation_set_tries_default_set_flag, &animation, false) ||
			!path_choose_climb_marker(actor_index, object_index, movement_settings->radius, &marker, &target))
			goto failed;
		minimum_alignment = k_climb_alignment;
		break;

	case _obstacle_vault:
		if (!unit_animation_get_start_matrix(actor->unit_index, _animation_vault, _animation_enter,
			k_animation_set_is_unused_flag | k_animation_set_tries_default_set_flag, &animation, false) ||
			!path_choose_vault_marker(actor_index, object_index, movement_settings->radius, &marker, &target))
			goto failed;
		minimum_alignment = k_vault_alignment;
		break;

	default:
		goto failed;
	}

	{
		vector3f direction;
		vector3d_from_points3d(&actor->position, &target, &direction);
		direction.k = 0.0f;
		real distance = vector3f_normalize_get_length(&direction);

		// A target must be ahead and within reach. Otherwise all outputs stay unchanged.
		// The reach is -1.3 times the animation's starting X, so the animation must start at a negative X.
		if (distance > 0.0f &&
			animation.position.x * k_transition_reach_scale > distance &&
			dot3f(&actor->forward, &direction) > 0.0f)
		{
			// The line to the target can run either way along the marker's left axis.
			if (fabs(dot3f(&marker.matrix.left, &direction)) < minimum_alignment)
				goto failed;

			// The actor must also face the target closely enough to attempt the move.
			if (dot3f(&actor->forward, &direction) > k_transition_facing_cosine)
			{
				result = false;
				actor_remember_transition_object(actor_index, object_index);

				s_path_settings settings;
				actor_build_path_settings(actor_index, &settings);

				s_unit_request request;
				bool can_move = false;

				// Even a height outside the actor's limits counts as an attempt.
				switch (obstacle_action)
				{
				case _obstacle_climb:
					if (path_can_climb_height(&actor->position, &target, &settings))
					{
						request.type = _unit_request_climb_obstacle;
						can_move = true;
					}
					break;

				case _obstacle_vault:
					if (path_can_vault_height(&actor->position, &target, &settings))
					{
						request.type = _unit_request_vault_obstacle;
						can_move = true;
					}
					break;
				}

				if (can_move)
				{
					// This copies direction into request.positioned_pose.facing.
					// The facing is written through its address to match the original's code.
					*(vector3f *)((byte *)&request + (long)offsetof(s_unit_request, positioned_pose.facing)) = direction;
					request.positioned_pose.point = target;
					result = unit_request_dispatch(actor->unit_index, &request);

					if (result)
					{
						actor->blocking_object_index = NONE;
						actor->obstacle_action = NONE;
						goto completed;
					}
				}

				// A successful fallback jump clears the obstacle. The failed pose still takes the
				// failure path below, stopping movement and remembering the obstacle.
				if (allow_jump && actor_try_jump_to_point(actor_index, NULL, &target, true))
				{
					actor->blocking_object_index = NONE;
					actor->obstacle_action = NONE;
				}

				if (!result)
					failed = true;
			}
			else
			{
				// Turn in place toward the target.
				*direction_out = direction;
				*movement_axis_out = _movement_axis_forward;
				*movement_out = *g_real_math_zero_vector3d;
				actor->requires_precise_facing = true;
				actor->can_turn_freely = false;
				actor->is_moving = false;
			}

completed:
			result = true;
			if (failed)
				goto failed;

			return result;
		}

		goto done;
	}

failed:
	// Only an attempt has set result to true here. Earlier failures return false.
	// The timer update stays written out as in the original code.
	*movement_out = *g_real_math_zero_vector3d;
	actor = actor_get(actor_index);
	actor->transition_object_index = object_index;
	actor->transition_memory_ticks = g_game_time_globals->ticks_per_second * k_transition_memory_seconds;

done:
	return result;
}

// Offset the point by the vector times the signed scale.
static inline void point_along_vector2d(point2f const *point, vector2f const *vector, real scale, point2f *result)
{
	result->x = vector->i * scale + point->x;
	result->y = vector->j * scale + point->y;
}

// Traces a straight approach through the walkable sectors and past the obstacles.
// Each side starts one radius from the center or closer if a sector edge blocks the way.
// Returns true if it is blocked or the start sector is missing. avoidance_trace_clearance explains the options.
static inline bool avoidance_trace_obstacles(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
	short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
	real radius, real distance, bool skip_edge_checks, bool stop_at_goal, bool ignore_flagged, s_avoidance_trace *trace)
{
	return avoidance_trace_clearance(pathfinding, obstacles, ignored_obstacle, origin, sector, target_sector,
		direction, radius, distance, skip_edge_checks, stop_at_goal, ignore_flagged, 0, trace);
}

// Normalizes the heading and returns its length, or zero for a negligible heading.
PRIVATE inline real movement_normalize2d(point2f *direction)
{
	real length = (real)sqrt(direction->x * direction->x + direction->y * direction->y);
	if (!(fabs(length) < k_real_math_minimum_length))
	{
		real inverse = 1.0f / length;
		direction->x *= inverse;
		direction->y *= inverse;
	}
	else
		length = 0.0f;
	return length;
}

// Return the angle in radians between the original approach and one shifted sideways for the turn.
// Left turns give negative corrections. A blocked approach gives zero.
// A forward distance of 0.11 turn radii or less to the adjusted point also gives zero.
// A starting sector of NONE skips the obstacle trace. The clearance test rejects
// k_pathfinding_invalid_index (0xffff) as blocked before tracing.
// @retail 0x1f99d0
real actor_get_turn_adjustment(long actor_index, long object_index, short turn_type, point2f const *target,
	point2f const *origin, point2f const *outgoing_direction, s_obstacle_list const *obstacles)
{
	/* The extra reference matches the original's code. */
	point2f const *const *origin_reference = &origin;
	point2f const *start_point = *origin_reference;
	s_actor_view *actor = actor_get(actor_index);
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index, object_get(object_index)->tag_index);
	real result = 0.0f;
	real radius = settings->waypoint_turn_radius;
	point2f direction;
	vector2d_from_points2d(start_point, target, &direction);
	movement_normalize2d(&direction);
	vector2f side = { 0.0f - direction.y, direction.x };
	// The steering inputs store horizontal vectors as pairs of point coordinates.
	bool left = dot_product2d((vector2f const *)outgoing_direction, &side) > 0.0f;
	point2f center;

	// Place the turn center on the inside of the bend.
	if (turn_type == _turn_at_destination)
	{
		vector2f perpendicular = { 0.0f - outgoing_direction->y, outgoing_direction->x };
		if (left)
			point_along_vector2d(target, &perpendicular, radius, &center);
		else
			point_along_vector2d(target, &perpendicular, 0.0f - radius, &center);
	}
	else if (turn_type == _turn_at_intermediate_point)
	{
		point2f difference;
		vector2d_from_points2d(outgoing_direction, &direction, &difference);
		normalize2d(&difference);
		point_along_vector2d(target, (vector2f const *)&difference, -radius, &center);
	}
	else
		goto done;

	// The adjusted point lies one radius from the center, sideways toward the outside of the turn.
	point2f adjusted;
	if (left)
		point_along_vector2d(&center, &side, 0.0f - radius, &adjusted);
	else
		point_along_vector2d(&center, &side, radius, &adjusted);
	real lateral = dot_product2d((vector2f const *)&adjusted, &side) - dot_product2d((vector2f const *)start_point, &side);
	real forward = adjusted.y * direction.y;
	forward += adjusted.x * direction.x;
	forward -= dot_product2d_stepwise((vector2f const *)start_point, (vector2f const *)&direction);
	real forward_minimum = radius * k_turn_minimum_radii;
	if (forward > forward_minimum)
	{
		// Phase in the lateral correction as the approach gets longer.
		real fraction = forward > radius * k_turn_full_adjustment_radii ? 1.0f :
			(forward - forward_minimum) / (radius * k_turn_adjustment_span);
		real offset = (fraction * k_turn_offset_scale - 1.0f) * lateral;
		point2f waypoint;
		point_along_vector2d(&adjusted, &side, offset, &waypoint);
		point2f desired;
		vector2d_from_points2d(start_point, &waypoint, &desired);
		real distance = movement_normalize2d(&desired);
		vector3f local_direction = { desired.x, desired.y, 0.0f };
		point3f local_origin = { start_point->x, start_point->y, actor->position.z };
		path_node_vector_from_world(actor->path_location.point.binding_index, &local_direction, &local_direction);
		path_node_point_from_world(actor->path_location.point.binding_index, &local_origin, &local_origin);

		// Reject a turn that would cut through an obstacle.
		long sector = actor->path_location.sector_index;
		if (sector != NONE)
		{
			s_avoidance_trace trace;
			// The clearance test takes just the first two coordinates of the local point.
			if (avoidance_trace_obstacles(pathfinding_get_current_block(),
				obstacles, NONE, (point2f *)&local_origin, sector, NONE,
				&local_direction.xy, settings->clearance_radius, distance, false, false, false, &trace))
				goto done;
		}
		real cosine = dot_product2d((vector2f const *)&desired, (vector2f const *)&direction);
		cosine = (real)(cosine > 1.0f ? 1.0 : cosine);
		result = arccosine_clamped(cosine);
		if (left)
			result = 0.0f - result;
	}
done:
	return result;
}

// Returns how far the unit's body marker lies ahead of the perch along its horizontal facing.
PRIVATE __forceinline real actor_approach_dot_product(point2f const *direction, point2f const *offset)
{
	real dot_product = 0.0f;
	dot_product = direction->x * offset->x + direction->y * offset->y;
	return dot_product;
}

// Returns true for a clear line from the unit's body marker to a perch. The marker must be less than
// 3.5 units away and more than 1.2 units ahead along the perch's horizontal facing.
// The trace can hit something within about 0.3 units of the perch.
// @retail 0x1f9580
bool actor_can_approach_perch_directly(long actor_index, s_reference reference)
{
	// Taking the address keeps the reference on the stack.
	(void)&reference;
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_firing_position_definition_view *target = firing_position_resolve_reference(reference);
	bool result = false;
	if (target && (target->flags & k_firing_position_perch_flag) && actor->unit_index != NONE)
	{
		point3f origin, destination;
		unit_get_body_marker_position(actor->unit_index, &origin);
		path_point_get_world_position(&target->point, &destination);
		vector3f perch_to_body;
		vector3d_from_points3d(&destination, &origin, &perch_to_body);
		real distance_squared = perch_to_body.i * perch_to_body.i + perch_to_body.j * perch_to_body.j +
			perch_to_body.k * perch_to_body.k;
		if (distance_squared < k_direct_perch_distance_squared)
		{
			vector3f facing;
			firing_position_get_world_facing(&facing, reference);
			point2f direction;
			direction.x = facing.i;
			direction.y = facing.j;
			if (normalize2d(&direction) > 0.0f)
			{
				point2f planar_offset;
				planar_offset.x = origin.x - destination.x;
				planar_offset.y = origin.y - destination.y;
				if (actor_approach_dot_product(&direction, &planar_offset) > k_direct_perch_forward_distance && actor->unit_index != NONE)
				{
					s_collision_test_result collision;
					collision.material_type = NONE;
					vector3f ray;
					vector3d_from_points3d(&origin, &destination, &ray);
					if (!collision_trace_line(k_collision_path_clearance_mask, &origin, &ray, object_get_root(actor->unit_index),
						NONE, &collision) || collision.t >= 1.0f ||
						(1.0f - collision.t) * (1.0f - collision.t) * distance_squared < k_perch_clearance_squared)
						result = true;
				}
			}
		}
	}
	return result;
}
