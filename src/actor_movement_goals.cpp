// @flags /O2 /arch:SSE /Gr
/* Setting an actor's movement goal and asking for a path to it. The goal types are 0 none, 1 stay in
   place, 2 a point in a path sector, 3 a point reached directly, 4 a firing position, 5 a firing
   position reached directly, 6 a perch and 7 a prop. Setting the same point or firing position again
   only plans the path anew when that is due. */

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
#include "real_math_types.h"
#include "firing_position_ownership.h"
#include <string.h>
#include "props.h"
#include "vocalization_selection.h"
#include "actor_path_planning.h"
#include "firing_position_approaches.h"
#include "path_transitions.h"
#include "path_sector_traces.h"
#include "simulation_entity_create.h"
#include "render_light_setup.h"
#include "object_queries.h"
#include "ai_path_locations.h"
#include "actor_threat_assessment.h"

enum
{
	_cover_pose_1 = 1,
	_cover_pose_2 = 2,
	_cover_pose_3 = 3,
	_dynamic_firing_set_cover = 1,
	_flight_steering_reset = 0
};

#define k_dynamic_firing_set_index_mask 0x7fff
#define k_goal_point_tolerance 0.1f
#define k_cover_forward_alignment_minimum 0.99f
#define k_default_braking_maximum_speed 2.5f
#define k_default_braking_acceleration 15.0f
#define k_default_braking_deceleration 24.0f

// The search candidate supplies the pose. A dynamic position takes its transform from the marker.
struct s_actor_cover_pose
{
	byte unknown00[0x5c];
	short type;
	byte unknown5e[2];
	point3f point;
	vector3f direction;
};
CHECK_SIZE(s_actor_cover_pose, 0x78);
CHECK_OFFSET(s_actor_cover_pose, type, 0x5c);
CHECK_OFFSET(s_actor_cover_pose, point, 0x60);

struct s_actor_cover_marker
{
	byte unknown00[0x54];
	point2f direction;
	byte unknown5c[4];
	point3f point;
	byte unknown6c[4];
};
CHECK_SIZE(s_actor_cover_marker, 0x70);
CHECK_OFFSET(s_actor_cover_marker, direction, 0x54);
CHECK_OFFSET(s_actor_cover_marker, point, 0x60);

CHECK_OFFSET(s_path_search_state, location, 0x70);
CHECK_SIZE(s_path_location, 0x1c);

// Sends the actor to the start of a cover animation (pose 1 to 3). Bit 0x8000 in block_or_type selects
// a dynamic cover marker instead of a scenario position. A usable pose sets available_out before path
// planning. Only success supplies the pose point, world direction and type and claims the position.
// @retail 0x1f4a20
bool actor_set_cover_pose_goal(s_actor_cover_pose const *pose, long actor_index, s_reference reference,
	s_actor_cover_marker const *markers, bool peek, s_path_node_position *pose_point_out, vector3f *direction_out,
	signed char *type_out, bool *available_out)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	actor_update_path_location(actor_index);
	s_firing_position_definition_view *target = firing_position_resolve_reference(reference);
	s_path_node_position pose_point;
	s_path_node_position approach_point;
	vector3f direction;
	long sector;
	signed char type;

	// Scenario poses already have a point and facing in the path node frame.
	if (!(reference.block_or_type & k_dynamic_firing_position_flag))
	{
		if (!pose->type)
			goto done;
		if (!firing_position_find_cover_start(actor_index, (s_path_node_position *)target, target->sector_index,
			pose->type, peek, &pose->point, &pose->direction, &approach_point, &sector))
			goto done;
		pose_point.point = pose->point;
		pose_point.output_index = ((s_path_node_position *)target)->output_index;
		type = (signed char)pose->type;
		if (!path_node_vector_to_world(((s_path_node_position *)target)->output_index, &pose->direction, &direction))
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
		point3f const *point = &markers[reference.entry_index].point;
		path_node_point_from_world(record->point.output_index, point, &pose_point.point);
		pose_point.output_index = record->point.output_index;
		if (pose->type != _cover_pose_1 && pose->type != _cover_pose_2 && pose->type != _cover_pose_3)
			goto done;
		type = (signed char)pose->type;
		direction.i = -1.0f * markers[reference.entry_index].direction.x;
		direction.j = -1.0f * markers[reference.entry_index].direction.y;
		direction.k = 0.0f;
		if (!(vector3f_normalize_get_length(&direction) > 0.0f))
			goto done;

		// Find where the entry animation begins relative to the marker.
		long mode = NONE;
		switch (type)
		{
		case _cover_pose_1:
			mode = peek ? _animation_peek_1 : _animation_cover_1;
			break;
		case _cover_pose_2:
			mode = peek ? _animation_peek_2 : _animation_cover_2;
			break;
		case _cover_pose_3:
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
		path_node_point_from_world(record->point.output_index, &adjusted, &approach_point.point);
		approach_point.output_index = record->point.output_index;
		if (!path_find_reachable_sector(&record->point.point, &approach_point.point, record->sector_index, &sector))
			goto done;
	}

	*available_out = true;
	/* Keeps the current point if the actor already covers or peeks (modes 6 and 7) here facing this way. */
	if (actor->path_location.point.output_index == ((s_path_node_position *)target)->output_index)
	{
		s_slot_object_view *unit = object_get(actor->unit_index);
		short pose_mode = UNIT_ACTIONS_GET((s_unit_record *)unit)->pose_mode;
		if (pose_mode == _unit_pose_cover || pose_mode == _unit_pose_peek)
		{
			point3f world;
			point3f position;
			path_point_get_world_position(&pose_point, &world);
			object_get_world_position(actor->unit_index, &position);
			unit = object_get(actor->unit_index);
			vector3f forward;
			long parent_index = ((s_object_common_datum *)unit)->parent_index;
			if (parent_index == NONE)
				forward = ((s_object_common_datum *)unit)->forward;
			else
			{
				signed char node = ((s_object_common_datum *)unit)->attached_node_index;
				s_slot_object_view *parent = object_get(parent_index);
				transform4x3f const *matrix = (transform4x3f const *)((byte *)parent +
					((s_object_common_datum *)parent)->node_matrices_offset) + node;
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
				(forward.j * direction.j + forward.i * direction.i) + forward.k * direction.k > k_cover_forward_alignment_minimum)
				approach_point = actor->path_location.point;
		}
	}

	if (actor_set_point_goal(actor_index, &approach_point, sector, NONE, false))
	{
		actor->is_cover_goal = true;
		result = true;
		*pose_point_out = pose_point;
		*direction_out = direction;
		*type_out = type;
		actor_claim_firing_position(actor_index, reference);
	}
done:
	return result;
}

// Clear the goal's movement options. actor_reset_movement_goal clears the route and saved link exclusions.
inline void actor_movement_goal_reset(s_actor_movement_goal *goal)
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

// Makes the actor stay where it is. A moving vehicle in forward flight gets its present
// position as a point to pass through instead.
// @retail 0x1f4280
bool __stdcall actor_hold_position(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->steering_mode == _actor_steer_forward_flight && actor->is_moving)
	{
		s_path_node_position point;
		point.point = actor->position;
		point.output_index = NONE;
		return actor_set_point_goal(actor_index, &point, NONE, NONE, true);
	}
	actor_claim_firing_position(actor_index, g_firing_position_none);
	if (actor->goal_type != _goal_hold_position)
		actor->goal_type = _goal_hold_position;
	return actor_plan_path(actor_index, 0);
}

// Ground actors need a sector. A point within 0.1 of the current goal in the same sector keeps its options.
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
			actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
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

// Sets a direct point goal without a path sector.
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
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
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

// Makes a firing position the goal, of type 4, 5 or 6. search is a path search already made for this
// actor, or NULL to make a new one. Keeping the same goal ignores search while link exclusions are active.
// @retail 0x1f46f0
bool __stdcall actor_set_firing_position_goal(long actor_index, short goal_type, s_reference reference, byte *search, bool can_pass_through)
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
		if (search)
			memcpy(&actor->path_exclusion_mask, &((s_path_search_state *)search)->location, sizeof(s_path_location));
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = goal_type;
		actor->firing_position_reference = reference;
		actor->is_final_perch_approach = false;
		actor->has_evaded = false;
		actor->can_pass_through = can_pass_through;
		result = actor_plan_path(actor_index, (long)search);
	}
	return result;
}

/* Estimates travel to a stop and travel while accelerating to top speed and then stopping.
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
			s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[vehicle->definition_index & 0xffff].bytes;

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
			s_biped_definition *definition = (s_biped_definition *)g_tag_instances[unit->definition_index & 0xffff].bytes;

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

// Rebuild the goal when the prop moves more than the goal radius from the previous destination.
// Flyers measure to the torso. Ground actors also reset when the sector or path node changes.
// A reset clears the requested pass-through flag. Both cases still call actor_plan_path.
// @retail 0x1f4810
bool __stdcall actor_set_prop_goal(long actor_index, long prop_ref_index, real distance, bool can_pass_through)
{
	s_actor_view *actor = actor_get(actor_index);
	/* The volatile writes to reset match the original's code. */
	bool reset = false;

	actor_claim_firing_position(actor_index, g_firing_position_none);
	actor->can_pass_through = can_pass_through;
	if (actor->goal_type == _goal_prop && actor->goal_prop_ref_index == prop_ref_index &&
		actor->prop_radius == distance)
	{
		real separation = 0.0f;
		s_actor_object_observation *state = prop_state_get_from_ref((s_prop_datum *)prop_node_get(prop_ref_index));
		prop_update_path_location(prop_ref_index);
		if (actor->is_flying)
			separation = path_point_world_distance(&actor->destination, &state->torso_marker_point);
		else
		{
			actor->destination = ((s_prop_state_view *)state)->location;
			if (actor->path_destination.output_index == state->output_index &&
				actor->path_destination_sector_index == state->sector_index)
			{
				separation = path_point_distance(&actor->path_destination, &((s_prop_state_view *)state)->location);
			}
			else
				reset = true;
		}
		if (separation > distance)
			*(bool volatile *)&reset = true;
	}
	else
		*(bool volatile *)&reset = true;
	if (reset)
	{
		s_prop_node_view *node = prop_node_get(prop_ref_index);
		s_prop_state_view *state = prop_node_state(node);
		actor_reset_movement_goal(actor_index);
		actor_movement_goal_reset((s_actor_movement_goal *)&actor->goal_type);
		actor->goal_type = _goal_prop;
		actor->goal_prop_ref_index = prop_ref_index;
		actor->prop_radius = distance;
		actor->target_object_index = state->vehicle_index != NONE ? state->vehicle_index : node->object_index;
		if (actor->is_flying)
			actor->flight_steering_mode = _flight_steering_reset;
	}
	bool result = actor_plan_path(actor_index, 0);
	prop_mark_unreachable(prop_ref_index, actor_index, !result);
	return result;
}
