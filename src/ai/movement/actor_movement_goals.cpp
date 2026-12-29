// @flags /O2 /arch:SSE /Gr
/* These functions set an actor's movement goal and ask for a path to it. Start at actor_set_point_goal.
   The goal types are 0 none, 1 stay in place, 2 a point, 3 a direct point,
   4 a firing position, 5 a direct firing position, 6 a perch and 7 a prop
   (an object or swarm known to the actor).
   Direct goals use the flight route test without a sector, even for ground actors.
   For type 2, a ground actor needs a path sector (a patch of walkable ground). A flyer can omit it.
   Repeating a point or firing position goal only triggers a new path search when one is due.
   Passing g_firing_position_none to actor_claim_firing_position releases the position the actor holds.
   actor_estimate_braking_travel estimates how far the actor travels if it brakes now or first
   accelerates to top speed and then brakes. */

#include "object_kinds.h"
#include "unit_request_ticks.h"
#include "vehicle_tag_definition.h"
#include "actor_movement.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_path_movement.h"
#include "path_point_positions.h"
#include "actor_movement_goals.h"
#include "dynamic_firing_points.h"
#include "actor_firing_position_request.h"
#include "object_markers.h"
#include "real_math_types.h"
#include "firing_position_ownership.h"
#include <string.h>
#include "props.h"
#include "path_node_bindings.h"
#include "actor_path_planning.h"
#include "firing_position_approaches.h"
#include "path_transitions.h"
#include "path_sector_traces.h"
#include "simulation_entity_create.h"
#include "vector_magnitudes.h"
#include "object_queries.h"
#include "ai_path_locations.h"
#include "actor_threat_assessment.h"

#define k_goal_point_tolerance 0.1f
#define k_cover_facing_cosine 0.99f
#define k_default_braking_maximum_speed 2.5f
#define k_default_braking_acceleration 15.0f
#define k_default_braking_deceleration 24.0f

CHECK_OFFSET(s_path_search_state, link_exclusions, 0x70);
CHECK_SIZE(s_path_link_exclusions, 0x1c);

// Return true if the actor sets a goal for the start of a cover or peek animation and claims the position.
// The bit k_dynamic_firing_position_flag in block_or_type selects a dynamic cover marker instead of a scenario position.
// Initialize available_out to false. A usable pose sets available_out before path planning.
// Only success supplies the pose point, world direction and cover side.
// @retail 0x1f4a20
bool actor_set_cover_pose_goal(s_firing_position_candidate_view const *candidate, long actor_index, s_reference reference,
	s_object_marker const *markers, bool peek, s_path_node_position *pose_point_out, vector3f *direction_out,
	signed char *cover_side_out, bool *available_out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	actor_update_path_location(actor_index);
	s_firing_position_definition_view *target = firing_position_resolve_reference(reference);
	s_path_node_position pose_point;
	s_path_node_position approach_point;
	vector3f direction;
	long sector;
	signed char cover_side;

	// Scenario poses already have a point and facing. Both are relative to the object node that
	// binding_index selects, or in world space if it is NONE.
	if (!(reference.block_or_type & k_dynamic_firing_position_flag))
	{
		if (!candidate->cover_side)
			goto done;
		if (!firing_position_find_cover_start(actor_index, &target->point, target->sector_index,
			candidate->cover_side, peek, &candidate->cover_point, &candidate->cover_normal, &approach_point, &sector))
			goto done;
		pose_point.point = candidate->cover_point;
		pose_point.binding_index = target->binding_index;
		cover_side = (signed char)candidate->cover_side;
		if (!path_node_vector_to_world(target->binding_index, &candidate->cover_normal, &direction))
			goto done;
	}
	else
	{
		// Face opposite the horizontal projection of the marker's up axis.
		if (!markers)
			goto done;
		s_dynamic_firing_set *record = (s_dynamic_firing_set *)(g_ai_dynamic_firing_points->data +
			(reference.block_or_type & k_dynamic_firing_set_index_mask) * sizeof(s_dynamic_firing_set));
		if (record->type != _dynamic_firing_set_cover)
			goto done;
		point3f const *point = &markers[reference.entry_index].matrix.position;
		path_node_point_from_world(record->point.binding_index, point, &pose_point.point);
		pose_point.binding_index = record->point.binding_index;
		if (candidate->cover_side != _cover_side_right && candidate->cover_side != _cover_side_left &&
			candidate->cover_side != _cover_side_center)
			goto done;
		cover_side = (signed char)candidate->cover_side;
		direction.i = -1.0f * markers[reference.entry_index].matrix.up.i;
		direction.j = -1.0f * markers[reference.entry_index].matrix.up.j;
		direction.k = 0.0f;
		if (!(vector3f_normalize_get_length(&direction) > 0.0f))
			goto done;

		// Find where the entry animation begins relative to the marker.
		long mode = NONE;
		switch (cover_side)
		{
		case _cover_side_right:
			mode = peek ? _animation_peek_1 : _animation_cover_1;
			break;
		case _cover_side_left:
			mode = peek ? _animation_peek_2 : _animation_cover_2;
			break;
		case _cover_side_center:
			mode = peek ? _animation_peek_3 : _animation_cover_3;
			break;
		}
		point3f adjusted;
		if (actor_index != NONE)
		{
			transform4x3f matrix;
			s_actor_view *path_actor = actor_get(actor_index);
			if (!path_build_animation_start_transform(path_actor->unit_index, mode, _animation_enter, point, &direction, &matrix))
				goto done;
			adjusted = matrix.position;
		}
		else
			adjusted = *point;
		path_node_point_from_world(record->point.binding_index, &adjusted, &approach_point.point);
		approach_point.binding_index = record->point.binding_index;
		if (!path_find_reachable_sector(&record->point.point, &approach_point.point, record->sector_index, &sector))
			goto done;
	}

	*available_out = true;
	/* Keeps the current point if the actor already covers or peeks (modes 6 and 7) here facing this way. */
	if (actor->path_location.point.binding_index == target->binding_index)
	{
		s_slot_object_view *unit = object_get(actor->unit_index);
		// Only the unit record gives the offset of the action block.
		short pose_mode = UNIT_ACTIONS_GET((s_unit_record *)unit)->pose_mode;
		if (pose_mode == _unit_pose_cover || pose_mode == _unit_pose_peek)
		{
			point3f world;
			point3f position;
			path_point_get_world_position(&pose_point, &world);
			object_get_world_position(actor->unit_index, &position);
			unit = object_get(actor->unit_index);
			vector3f forward;
			// For an attached unit, include the parent node's rotation.
			long parent_index = unit->parent_index;
			if (parent_index == NONE)
				forward = unit->forward;
			else
			{
				signed char node = unit->attached_node_index;
				s_slot_object_view *parent = object_get(parent_index);
				// The node lookup stays expanded to match the original compiler's inlining.
				transform4x3f const *matrix = (transform4x3f const *)((byte *)parent +
					parent->node_matrices_offset) + node;
				vector3f const *local_forward = &unit->forward;
				real x = local_forward->i;
				real y = local_forward->j;
				real z = local_forward->k;
				forward.i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
				forward.j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
				forward.k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
			}
			real x = world.x - position.x;
			real y = world.y - position.y;
			real z = world.z - position.z;
			if (k_goal_point_tolerance * k_goal_point_tolerance > z * z + y * y + x * x &&
				(forward.j * direction.j + forward.i * direction.i) + forward.k * direction.k > k_cover_facing_cosine)
				approach_point = actor->path_location.point;
		}
	}

	// Claim the firing position when the actor accepts the approach goal.
	if (actor_set_point_goal(actor_index, &approach_point, sector, NONE, false))
	{
		actor->is_cover_goal = true;
		result = true;
		*pose_point_out = pose_point;
		*direction_out = direction;
		*cover_side_out = cover_side;
		actor_claim_firing_position(actor_index, reference);
	}
done:
	return result;
}

// Clear the goal type and its movement options.
// The goal record starts at goal_type in the actor.
// actor_reset_movement_goal clears the route and saved link exclusions.
inline void actor_movement_goal_clear_record(s_actor_movement_goal *goal)
{
	goal->goal_type = _goal_none;
	goal->can_pass_through = false;
	goal->pass_through_speed = 0.0f;
	goal->speed_scale = 0.0f;
	goal->arrival_radius_override = 0.0f;
	goal->prop_radius = 0.0f;
	goal->has_pass_direction = false;
	goal->has_facing_override = false;
	goal->target_object_index = NONE;
	goal->is_cover_goal = false;
}

// Request a stop and return true if the path planner accepts the request.
// A moving vehicle in forward flight gets its present position as a point to pass through instead.
// @retail 0x1f4280
bool __stdcall actor_hold_position(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->steering_mode == _actor_steer_forward_flight && actor->is_moving)
	{
		s_path_node_position point;
		point.point = actor->position;
		point.binding_index = NONE;
		return actor_set_point_goal(actor_index, &point, NONE, NONE, true);
	}
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->goal_type != _goal_hold_position)
		actor->goal_type = _goal_hold_position;
	return actor_plan_path(actor_index, 0);
}

// Return true if the actor accepts the point as its goal. Return false if path planning fails.
// A ground actor without a destination sector drops its goal and returns false.
// A point within 0.1 units of the current point goal in the same sector keeps the old
// movement options. Reusing the goal can return true without a new path search.
// @retail 0x1f4460
bool actor_set_point_goal(long actor_index, s_path_node_position const *point, long sector_index, long target_object_index, bool can_pass_through)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_flying && sector_index == NONE)
	{
		actor_reset_movement_goal(actor_index);
		result = false;
	}
	else
	{
		actor_claim_firing_position(actor_index, g_firing_position_none);
		if (actor->goal_type == _goal_point && actor->goal_sector_index == sector_index &&
			!(path_point_distance_squared(point, &actor->goal_target) > k_goal_point_tolerance * k_goal_point_tolerance))
		{
			if (actor->can_update_path && !actor->has_attempted_path_search)
				result = actor_plan_path(actor_index, 0);
		}
		else
		{
			actor_reset_movement_goal(actor_index);
			actor_movement_goal_clear_record((s_actor_movement_goal *)&actor->goal_type);
			actor->goal_type = _goal_point;
			actor->can_pass_through = can_pass_through;
			actor->goal_target = *point;
			actor->goal_sector_index = sector_index;
			actor->target_object_index = target_object_index;
			if (actor->is_flying)
				actor->flight_steering_mode = _flight_steering_reset;
			result = actor_plan_path(actor_index, 0);
		}
	}
	return result;
}

// Return true if the actor accepts a direct point goal without a path sector.
// Repeating the goal keeps the old movement options and succeeds without a search
// unless a path update is due and the actor has yet to try one this tick.
// @retail 0x1f45c0
bool actor_set_direct_point_goal(long actor_index, s_path_node_position const *point, long target_object_index, bool can_pass_through)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->goal_type == _goal_direct_point &&
		!(path_point_distance_squared(point, &actor->goal_target) > k_goal_point_tolerance * k_goal_point_tolerance))
	{
		if (actor->can_update_path && !actor->has_attempted_path_search)
			result = actor_plan_path(actor_index, 0);
	}
	else
	{
		actor_reset_movement_goal(actor_index);
		actor_movement_goal_clear_record((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = _goal_direct_point;
		actor->can_pass_through = can_pass_through;
		actor->goal_target = *point;
		actor->goal_sector_index = NONE;
		actor->target_object_index = target_object_index;
		actor->flight_steering_mode = _flight_steering_reset;
		result = actor_plan_path(actor_index, 0);
	}
	return result;
}

// Return true if the actor accepts a firing position or perch as its goal.
// Pass the search that found the position, or NULL for a new route.
// Repeating the goal succeeds without a search unless a path update is due and the actor
// has yet to try one this tick. On that update, ignore search if path_exclusion_mask is positive.
// Its bits can exclude saved links or change how the route handles destructible obstacles.
// @retail 0x1f46f0
bool __stdcall actor_set_firing_position_goal(long actor_index, short goal_type, s_reference reference,
	s_path_search_state *search, bool can_pass_through)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	if (actor->goal_type == goal_type && REFERENCE_EQUAL(actor->firing_position_reference, reference))
	{
		if (actor->can_update_path && !actor->has_attempted_path_search)
		{
			if (actor->path_exclusion_mask > 0)
				search = NULL;
			result = actor_plan_path(actor_index, (long)search);
		}
	}
	else
	{
		actor_reset_movement_goal(actor_index);
		// The exclusion mask, link count and saved links form one s_path_link_exclusions.
		if (search)
			memcpy(&actor->path_exclusion_mask, &search->link_exclusions, sizeof(s_path_link_exclusions));
		actor_movement_goal_clear_record((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = goal_type;
		actor->firing_position_reference = reference;
		actor->is_final_perch_approach = false;
		actor->has_evaded = false;
		actor->can_pass_through = can_pass_through;
		result = actor_plan_path(actor_index, (long)search);
	}
	return result;
}

/* Estimate the distance to stop now or after accelerating to top speed.
   Both estimates use only the forward component of velocity.
   Flying bipeds and strafing vehicles use their own speed and acceleration limits.
   Others use fixed limits. Vehicles in other modes count as stationary. */
// @retail 0x1f40b0
void actor_estimate_braking_travel(long actor_index, real *stopping_distance, real *accelerate_and_stop_distance)
{
	s_actor_view *actor = actor_get(actor_index);
	real maximum_speed = k_default_braking_maximum_speed;
	real speed = 0.0f;
	real acceleration = k_default_braking_acceleration;
	real deceleration = k_default_braking_deceleration;

	if (actor->vehicle_index != NONE)
	{
		if (actor->steering_mode == _actor_steer_strafing_vehicle)
		{
			s_object_common_datum *vehicle = OBJECT_DATUM_AT(actor->vehicle_index);
			s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[vehicle->definition_index & k_tag_index_mask].bytes;

			speed = dot3f(&vehicle->linear_velocity, &vehicle->forward);
			maximum_speed = definition->speed.maximum;
			acceleration = definition->speed.acceleration;
			// The strafing vehicle uses its acceleration for braking too.
			deceleration = definition->speed.acceleration;
		}
	}
	else if (actor->unit_index != NONE)
	{
		s_biped_record *unit = (s_biped_record *)object_try_get(actor->unit_index, k_object_biped_flag);

		if (unit)
		{
			s_biped_definition *definition = (s_biped_definition *)g_tag_instances[unit->definition_index & k_tag_index_mask].bytes;

			speed = dot3f(&unit->linear_velocity, &unit->forward);
			if (unit->physics_mode == _biped_physics_flying)
			{
				maximum_speed = definition->biped.physics.flying_physics.max_velocity;
				acceleration = definition->biped.physics.flying_physics.acceleration;
				deceleration = definition->biped.physics.flying_physics.deceleration;
				if (actor->is_crouching && definition->biped.physics.flying_physics.crouch_velocity_modifier > 0.0f)
				{
					maximum_speed = definition->biped.physics.flying_physics.crouch_velocity_modifier * maximum_speed;
					acceleration = definition->biped.physics.flying_physics.crouch_velocity_modifier * acceleration;
					deceleration = definition->biped.physics.flying_physics.crouch_velocity_modifier * deceleration;
				}
			}
		}
	}

	if (stopping_distance)
		*stopping_distance = speed * speed / (deceleration * 2.0f);
	if (accelerate_and_stop_distance)
	{
		if (speed > maximum_speed)
			maximum_speed = speed;
		*accelerate_and_stop_distance = (maximum_speed * maximum_speed - speed * speed) / (acceleration * 2.0f) +
			maximum_speed * maximum_speed / (deceleration * 2.0f);
	}
}

// Set a prop as the actor's movement goal and return true if path planning succeeds.
// If the actor tracks the prop, mark it unreachable on failure and clear that mark on success.
// Rebuild the goal when the prop is farther than goal_radius from the point where the current route leads.
// Flyers measure to the torso.
// Ground actors also reset on a sector or path node change.
// A reset clears the requested pass-through flag.
// @retail 0x1f4810
bool __stdcall actor_set_prop_goal(long actor_index, long prop_ref_index, real goal_radius, bool can_pass_through)
{
	s_actor_view *actor = actor_get(actor_index);
	/* The volatile writes to reset match the original's code. */
	bool reset = false;

	actor_claim_firing_position(actor_index, g_firing_position_none);
	actor->can_pass_through = can_pass_through;
	if (actor->goal_type == _goal_prop && actor->goal_prop_ref_index == prop_ref_index &&
		actor->prop_radius == goal_radius)
	{
		real separation = 0.0f;
		// The observation lookup needs the full prop reference behind the node view.
		// Using the same node lookup here and below preserves the inlining of prop_node_get.
		s_actor_object_observation *state = prop_observation_get_from_ref((s_prop_ref *)prop_node_get(prop_ref_index));
		prop_update_path_location(prop_ref_index);
		if (actor->is_flying)
			separation = path_point_world_distance(&actor->destination, &state->torso_marker_point);
		else
		{
			actor->destination = state->path_position;
			if (actor->path_destination.binding_index == state->binding_index &&
				actor->path_destination_sector_index == state->sector_index)
			{
				separation = path_point_distance(&actor->path_destination, &state->path_position);
			}
			else
				reset = true;
		}
		if (separation > goal_radius)
			*(bool volatile *)&reset = true;
	}
	else
		*(bool volatile *)&reset = true;
	if (reset)
	{
		s_prop_node_view *node = prop_node_get(prop_ref_index);
		s_prop_observation_view *state = prop_node_observation(node);
		actor_reset_movement_goal(actor_index);
		actor_movement_goal_clear_record((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = _goal_prop;
		actor->goal_prop_ref_index = prop_ref_index;
		actor->prop_radius = goal_radius;
		actor->target_object_index = state->vehicle_index != NONE ? state->vehicle_index : node->object_index;
		if (actor->is_flying)
			actor->flight_steering_mode = _flight_steering_reset;
	}
	bool result = actor_plan_path(actor_index, 0);
	prop_mark_unreachable(prop_ref_index, actor_index, !result);
	return result;
}
