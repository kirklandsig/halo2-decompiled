// @flags /O2 /arch:SSE /Gr
/* Computes the speed and heading of one flock member. Start at flock_member_update_steering
   to see how it adds the forces in order of importance. It can also move a member back inside
   the flock volume or mark it for deletion when it reaches its destination. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "object_placement_flags.h"
#include "object_tag_definitions.h"
#include "creature_datum.h"
#include "scenario_flocks.h"
#include "normalize3d.h"
#include "vector_products.h"
#include <math.h>
#include "flock_steering.h"
#include "creature_object_type.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "vector_magnitudes.h"
#include "vector_angle_and_perpendicular.h"
#include "flock_avoidance.h"
#include "ai.h"

#define k_creature_physics_flying_bit 4
#define k_maximum_steering_strength 3.0f
#define k_default_arrival_radius 1.0f
#define k_moving_threshold_scale 0.7f

// Adds axis times scale to direction. scenario_flocks.cpp has the body.
inline void flock_add_direction(vector3f const *axis, real scale, vector3f *direction);

// Clears each stored wander direction that points against direction, the push from the boundary or a threat.
// The creature gradually turns from its previous random direction toward its current one.
// Clearing either direction affects later ticks. This tick's wander is already in the heading.
PRIVATE __forceinline void flock_cancel_opposing_wander(s_flock_member *member, vector3f const *direction)
{
	vector3f *current = &member->wander_state.current;
	vector3f *previous = &member->wander_state.previous;

	real projection = vector3d_dot_product_zyx(current, direction);
	if (projection < 0.0f)
		current->xyz = *g_real_math_origin3d;
	projection = vector3d_dot_product_zyx(previous, direction);
	if (projection < 0.0f)
		previous->xyz = *g_real_math_origin3d;
}

// Adds a force to the heading and adds its strength to the running total.
// It normalizes direction and trims the strength in place to keep the total at or below 3.
// Boundary and threat forces can already exceed that limit, so callers check the total first.
PRIVATE __forceinline void flock_add_steering_force(vector3f *heading, vector3f *direction,
	real *total_strength, real *strength)
{
	if (*total_strength + *strength > k_maximum_steering_strength)
		*strength = k_maximum_steering_strength - *total_strength;
	vector3f_normalize_get_length(direction);
	flock_add_direction(direction, *strength, heading);
	*total_strength += *strength;
}

// Writes the object's forward direction in world coordinates.
// This second declaration of the helper in slot_handler.h makes its call below inline, as in the original's code.
__forceinline void object_get_forward(long object_index, vector3f *forward);

// Sets a flock member's requested heading and speed. After wander, boundary steering and threat avoidance, the
// remaining steering strength goes to separation, alignment, the neighbors' center and the destination, in that order.
// Can reposition the member or mark it for deletion. A creature that is attached to another object or has no flock
// controller keeps its request.
// @retail 0x294380
void flock_member_update_steering(long flock_index, long member_object_index)
{
	s_flock *flock = &((s_flock *)g_ai_flock_pool->data)[flock_index & k_record_pool_index_mask];
	s_scenario_flock *definition = &((s_scenario_flocks_view *)g_scenario)->flocks[flock->definition_index];
	s_slot_object_view *creature = object_get(member_object_index);
	s_flock_member *member = flock_object_get_member((s_flock_object *)creature);
	if (creature->parent_index != NONE || !member)
		return;
	point3f member_position;
	real total_strength = 0.0f;
	object_get_world_position(member_object_index, &member_position);
	vector3f movement = *g_real_math_zero_vector3d;
	bool is_ground_creature = !TEST_FIELD_BIT((((s_creature_definition const *)
		g_tag_instances[creature->tag_index & k_tag_index_mask].bytes)->physics.flags >> k_creature_physics_flying_bit) & 1);
	real half_neighbor_radius = definition->neighbor_radius * 0.5f;
	// Vector addition and scaling treat these points as offsets from the world origin.
	point3f neighbor_position_sum = *g_real_math_origin3d;
	short neighbor_count = 0;
	vector3f alignment_direction = *g_real_math_zero_vector3d;
	vector3f separation_direction = *g_real_math_zero_vector3d;
	real nearest_non_neighbor_distance = k_real_max;
	point3f nearest_non_neighbor_position;
	real speed = definition->minimum_speed;
	real alignment_strength = 0.0f;
	real separation_strength = 0.0f;
	real avoidance_speed = 0.0f;
	vector3f heading;
	vector3f_scale(&creature->forward, definition->forward_weight, &heading);
	// The original's code clears movement a second time too.
	movement.i = 0.0f;
	movement.j = 0.0f;
	movement.k = 0.0f;

	// Only members within the viewing angle and radius count as neighbors.
	// The nearest other member in view gives an isolated creature a direction to follow.
	if (definition->neighbor_radius > 0.0f)
	{
		s_flock_member_iterator neighbor_iterator;
		neighbor_iterator.next_object_index = flock->first_member_index;
		neighbor_iterator.object_index = NONE;
		s_flock_object *neighbor_object;
		while ((neighbor_object = flock_member_iterator_next_inlined(&neighbor_iterator)) != NULL)
		{
			s_slot_object_view *neighbor = (s_slot_object_view *)neighbor_object;
			if (neighbor != creature)
			{
				point3f neighbor_position;
				object_get_world_position(neighbor_iterator.object_index, &neighbor_position);
				vector3f neighbor_offset;
				vector3d_from_points3d(&member_position, &neighbor_position, &neighbor_offset);
				real neighbor_distance = vector3f_normalize_get_length(&neighbor_offset);
				if (vector3d_dot_product_zyx(&neighbor_offset, &creature->forward) > (real)cos(definition->neighbor_half_angle))
				{
					if (definition->neighbor_radius > neighbor_distance && neighbor_distance > 0.0f)
					{
						// Closer neighbors have more say in the creature's heading.
						real inverse_distance_squared = 1.0f / (neighbor_distance * neighbor_distance);
						real neighbor_alignment = definition->alignment_weight * inverse_distance_squared;
						flock_add_direction(&neighbor->forward, neighbor_alignment, &alignment_direction);
						alignment_strength += neighbor_alignment;
						if (definition->separation_radius * definition->separation_radius > neighbor_distance * neighbor_distance)
						{
							real neighbor_separation = (inverse_distance_squared -
								1.0f / (definition->separation_radius * definition->separation_radius)) *
								definition->separation_weight;
							flock_add_direction(&neighbor_offset, -neighbor_separation, &separation_direction);
							separation_strength += neighbor_separation;
						}
						vector3f_add((vector3f *)&neighbor_position_sum, (vector3f *)&neighbor_position, (vector3f *)&neighbor_position_sum);
						neighbor_count++;
					}
					else if (nearest_non_neighbor_distance > neighbor_distance)
					{
						nearest_non_neighbor_distance = neighbor_distance;
						nearest_non_neighbor_position = neighbor_position;
					}
				}
			}
		}
	}

	// Only ground creatures spend steering strength on wandering.
	vector3f wander_direction;
	ai_update_wander_direction(&member->wander_state, is_ground_creature, definition->wander_magnitude,
		definition->minimum_wander_time, definition->maximum_wander_time, &wander_direction);
	if (is_ground_creature)
	{
		real wander_strength = vector3f_normalize_get_length(&wander_direction);
		if (wander_strength > 0.0f)
		{
			if (wander_strength > k_maximum_steering_strength)
				wander_strength = k_maximum_steering_strength;
			vector3f_normalize_get_length(&wander_direction);
			flock_add_direction(&wander_direction, wander_strength, &heading);
			total_strength = wander_strength;
		}
	}
	else
	{
		// Flying creatures add wander to the heading without counting it toward total strength.
		vector3f_add(&wander_direction, &heading, &heading);
	}

	// Flying creatures level off unless the boundary pushes them back.
	bool was_moved = false;
	vector3f boundary_direction;
	real boundary_strength;
	flock_compute_boundary_steering(definition, &member_position, &boundary_strength,
		&boundary_direction, is_ground_creature, &was_moved);
	flock_add_direction(&boundary_direction, boundary_strength, &heading);
	total_strength += boundary_strength;
	if (was_moved)
		object_set_position_and_axes(member_object_index, &member_position, NULL, NULL, NULL, false);
	if (boundary_strength > 0.0f)
		flock_cancel_opposing_wander(member, &boundary_direction);
	else if (!is_ground_creature)
		heading.k -= creature->forward.k * definition->leveling_weight;

	// Avoid players and disturbances before following the flock.
	vector3f threat_avoidance_direction;
	real threat_avoidance_strength = 0.0f;
	flock_compute_avoidance(flock, definition,
		&member_position, &threat_avoidance_direction, &threat_avoidance_strength, &avoidance_speed);
	if (threat_avoidance_strength > 0.0f)
	{
		// flock_compute_avoidance has already scaled the direction by the avoidance weight and strongest force.
		flock_add_direction(&threat_avoidance_direction, threat_avoidance_strength, &heading);
		total_strength += threat_avoidance_strength;
		flock_cancel_opposing_wander(member, &threat_avoidance_direction);
	}

	// Spend the remaining strength on spacing, matching headings, then regrouping.
	if (neighbor_count > 0)
	{
		if (total_strength < k_maximum_steering_strength)
		{
			flock_add_steering_force(&heading, &separation_direction, &total_strength, &separation_strength);
			if (total_strength < k_maximum_steering_strength)
			{
				flock_add_steering_force(&heading, &alignment_direction, &total_strength, &alignment_strength);
				if (total_strength < k_maximum_steering_strength)
				{
					real centre_weight = definition->cohesion_weight * (k_maximum_steering_strength - total_strength);
					point3f centre_position;
					vector3f_scale((vector3f *)&neighbor_position_sum, 1.0f / neighbor_count, (vector3f *)&centre_position);
					vector3f centre_offset;
					vector3d_from_points3d(&member_position, &centre_position, &centre_offset);
					real centre_distance = vector3f_normalize_get_length(&centre_offset);
					if (centre_distance > definition->cohesion_start_distance)
					{
						if (definition->full_cohesion_distance > centre_distance)
							centre_weight *= (centre_distance - definition->cohesion_start_distance) /
								(definition->full_cohesion_distance - definition->cohesion_start_distance);
						flock_add_steering_force(&heading, &centre_offset, &total_strength, &centre_weight);
					}
					if (centre_distance > definition->neighbor_radius)
						speed = definition->maximum_speed;
					else if (centre_distance > half_neighbor_radius)
						speed += (definition->maximum_speed - speed) * (centre_distance - half_neighbor_radius) /
							(definition->neighbor_radius - half_neighbor_radius);
				}
			}
		}
	}
	else if (k_real_max > nearest_non_neighbor_distance)
	{
		// With no neighbors, aim for the nearest member in view. The movement test below can still stop us.
		// This force bypasses the strength limit and does not count toward the movement threshold.
		vector3f nearest_offset;
		vector3d_from_points3d(&member_position, &nearest_non_neighbor_position, &nearest_offset);
		vector3f_normalize_get_length(&nearest_offset);
		flock_add_direction(&nearest_offset, definition->cohesion_weight, &heading);
		speed = definition->maximum_speed;
	}
	else
		speed = definition->minimum_speed;

	// Spend any remaining steering strength on reaching the destination.
	if (member->destination_index >= 0 && member->destination_index < definition->destination_count)
	{
		s_flock_destination *destination = &definition->destinations[member->destination_index];
		vector3f target_offset;
		vector3d_from_points3d(&member_position, &destination->position, &target_offset);
		real destination_distance = vector3f_normalize_get_length(&target_offset);
		// Only a positive distance inside the arrival radius marks the member for deletion.
		if (destination_distance > 0.0f)
		{
			real arrival_distance = k_default_arrival_radius;
			if (destination->arrival_radius > 0.0f)
				arrival_distance = destination->arrival_radius;
			if (arrival_distance > destination_distance)
				member->is_pending_deletion = true;
			else
			{
				real target_strength = definition->destination_weight;
				if (total_strength < k_maximum_steering_strength)
					flock_add_steering_force(&heading, &target_offset, &total_strength, &target_strength);
			}
		}
	}

	// A fleeing creature takes the faster of the two speeds.
	// movement becomes the throttle, relative to the creature, so i is forward.
	if (!(speed > avoidance_speed))
		speed = avoidance_speed;
	movement.i = speed;
	if (is_ground_creature)
	{
		movement.k = 0.0f;
		heading.k = 0.0f;
	}
	// Once moving, a member needs only 70 percent of the usual strength to keep moving.
	if (member->is_moving ?
		total_strength >= definition->movement_threshold * k_moving_threshold_scale :
		total_strength >= definition->movement_threshold)
	{
		if (vector3f_normalize_get_length(&heading) == 0.0f)
			object_get_facing_in_world(member_object_index, &heading, NULL);
		member->is_moving = true;
	}
	else
	{
		movement = *g_real_math_zero_vector3d;
		object_get_forward(member_object_index, &heading);
		member->is_moving = false;
	}
	s_creature_control_request request;
	creature_control_set_defaults(&request);
	request.throttle = movement;
	request.forward = heading;
	vector3f_get_up_for_forward(&heading, &request.up);
	creature_set_controlled(member_object_index, true);
	((s_creature_datum *)object_get(member_object_index))->request = request;
}
