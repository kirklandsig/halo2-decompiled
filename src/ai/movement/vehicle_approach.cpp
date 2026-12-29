// @flags /O2 /arch:SSE /Gr
// Finds the point an actor heads for to reach a place at a vehicle, such as a seat. The way leads around the
// body of the vehicle or to the place from above.

#include "base_definitions.h"
#include "object_datum.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "vector2f_products.h"
#include "vehicle_approach.h"
#include "view_projection_and_weather.h"
#include "path_sector_traces.h"

/* Distances are in world units. A vehicle is out of the way if its center lies farther along the route than
   k_approach_projection_limit, which counts the target as 1. */
#define k_approach_projection_limit 1.2f
#define k_approach_clearance_scale 1.1f  /* initial horizontal offset from the center in vehicle radii */
#define k_minimum_detour_distance_squared 0.0001f  /* 0.01, squared */
#define k_detour_push_range_squared 4.0f  /* k_detour_push_range, squared */
#define k_detour_push_range 2.0f  /* upper distance limit for trying to push a detour farther */
#define k_direct_approach_range 2.0f  /* horizontal distance at which a vertical approach stops aiming above the target */

CHECK_OFFSET(s_collision_test_result, material_type, 0x24);
CHECK_SIZE(s_collision_test_result, 0x5c);

/* Turns the horizontal direction a quarter turn to the left to find a way around the vehicle. */
static inline void vehicle_approach_left_perpendicular(vector2f const *direction, vector2f *left)
{
	left->i = 0.0f - direction->j;
	left->j = direction->i;
}

/* Turns the horizontal direction around. */
static inline void vehicle_approach_reverse_direction(vector2f *direction)
{
	direction->i = 0.0f - direction->i;
	direction->j = 0.0f - direction->j;
}

/* Returns the dot product. It sums the j term first to match the original's code. */
static inline real dot_product2d_j_first(vector2f const *first, vector2f const *second)
{
	real result = first->j * second->j;
	result += first->i * second->i;
	return result;
}

// Writes the actor's next point on the way to target_point and returns true for a vertical approach
// or when the ground probe finds a path sector. A sector is a piece of walkable ground used by the path search.
// On the ground the actor can take a sideways detour around the vehicle. The probe writes approach_point
// even when it finds no sector. approach_vertically selects the vertical approach. Boarding uses it
// when vertical boarding is enabled and the actor is flying or has the movement flight flag.
// It skips the probe and leaves sector_index untouched.
// Both outputs sector_index and is_detour are optional. A detour is a sideways or upward offset.
// @retail 0x1badc0
bool __stdcall vehicle_find_approach_point(long actor_index, long object_index, point3f const *target_point,
	s_path_node_position *approach_point, long *sector_index, bool approach_vertically, bool *is_detour)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;
	if (is_detour)
		*is_detour = false;
	if (!approach_vertically)
	{
		// Compare the horizontal route to the vehicle center before choosing a side.
		point3f destination = *target_point;
		s_slot_object_view *vehicle = object_get(object_index);
		point3f vehicle_center = vehicle->bounds_center;
		real vehicle_radius = vehicle->bounds_radius;
		point2f side_direction; // normalize2d takes a point2f
		(void)side_direction.x; // Keep this unused expression before computing the route, to match the original's code.
		// The same three components hold the point and then the vector built from it.
		vector3f target_then_offset_to_center = *(vector3f const *)target_point;
		vector3f actor_to_center;
		vector3f actor_to_target;
		actor_to_center.i = vehicle_center.x - actor->position.x;
		actor_to_target.i = target_then_offset_to_center.i - actor->position.x;
		actor_to_center.j = vehicle_center.y - actor->position.y;
		actor_to_target.j = target_then_offset_to_center.j - actor->position.y;
		vector3d_from_points3d(&target_then_offset_to_center.xyz, &vehicle_center, &target_then_offset_to_center);
		real target_distance_squared = actor_to_target.j * actor_to_target.j + actor_to_target.i * actor_to_target.i;
		if (target_distance_squared > 0.0f)
		{
			// The planar helpers take vector2f, while vector3f exposes its first two components as a point.
			real center_fraction = dot_product2d((vector2f const *)&actor_to_target,
				(vector2f const *)&actor_to_center) / target_distance_squared;

			// Project the center onto the route. If it falls ahead of the actor and less than
			// a fifth of the route beyond the target, pass on the side away from the center.
			if (center_fraction > 0.0f && center_fraction < k_approach_projection_limit)
			{
				vehicle_approach_left_perpendicular((vector2f const *)&actor_to_target, (vector2f *)&side_direction);
				if (dot_product2d((vector2f const *)&actor_to_center, (vector2f const *)&side_direction) > 0.0f)
					vehicle_approach_reverse_direction((vector2f *)&side_direction);
				if (normalize2d(&side_direction) > 0.0f)
				{
					vehicle_radius *= k_approach_clearance_scale;
					destination.x = side_direction.x * vehicle_radius + vehicle_center.x;
					destination.y = side_direction.y * vehicle_radius + vehicle_center.y;
					vector3f actor_to_destination;
					actor_to_destination.i = destination.x - actor->position.x;
					actor_to_destination.j = destination.y - actor->position.y;
					actor_to_destination.k = destination.z - actor->position.z;

					// For a detour more than 0.01 and less than two units from the actor, try to push
					// the destination by the shortfall. The push is perpendicular to the horizontal line
					// from the target to the vehicle's center. Choose the direction that does not point
					// back toward the actor. Skip the push if that direction cannot be normalized.
					real destination_distance_squared_then_distance = actor_to_destination.k * actor_to_destination.k +
						actor_to_destination.j * actor_to_destination.j + actor_to_destination.i * actor_to_destination.i;
					if (destination_distance_squared_then_distance > k_minimum_detour_distance_squared &&
						destination_distance_squared_then_distance < k_detour_push_range_squared)
					{
						destination_distance_squared_then_distance = (real)sqrt(destination_distance_squared_then_distance);
						vector3f push_direction;
						vehicle_approach_left_perpendicular((vector2f const *)&target_then_offset_to_center,
							(vector2f *)&push_direction);
						if (0.0f > dot_product2d_j_first((vector2f const *)&actor_to_destination,
							(vector2f const *)&push_direction))
							vehicle_approach_reverse_direction((vector2f *)&push_direction);
						push_direction.k = 0.0f;
						if (normalize2d(&push_direction.xy) > 0.0f)
						{
							real push_distance = k_detour_push_range - destination_distance_squared_then_distance;
							destination.x += push_direction.i * push_distance;
							destination.y += push_direction.j * push_distance;
							destination.z += push_direction.k * push_distance;
						}
					}
					if (is_detour)
						*is_detour = true;
				}
			}
		}

		// Probe below the chosen destination even when the route needed no detour.
		s_structure_bsp_tag *level_section = g_loaded_level_section;
		volatile long saved_pathfinding = 0; // Keep the volatile store, to match the original's code. The probe takes no pathfinding address.
		if (level_section->pathfinding_count > 0)
			saved_pathfinding = (long)level_section->pathfinding;
		s_collision_test_result ground_hit;
		ground_hit.material_type = NONE;
		// The probe writes the path point to approach_point and returns the sector index or NONE.
		long ground_sector_index = path_probe_ground_along_axis(g_real_math_up3d, &destination,
			approach_point, &ground_hit);
		if (ground_sector_index != NONE)
		{
			result = true;
			if (sector_index)
				*sector_index = ground_sector_index;
		}
	}
	else
	{
		real x_offset = actor->position.x - target_point->x;
		real y_offset = actor->position.y - target_point->y;
		real flat_distance = (real)sqrt(y_offset * y_offset + x_offset * x_offset);

		// Approach from above until the actor is close enough to go straight to the target.
		if (flat_distance > k_direct_approach_range)
		{
			approach_point->point.x = target_point->x + g_real_math_up3d->i;
			approach_point->point.y = target_point->y + g_real_math_up3d->j;
			approach_point->point.z = target_point->z + g_real_math_up3d->k;
			approach_point->binding_index = NONE;
			if (is_detour)
				*is_detour = true;
		}
		else
		{
			approach_point->point = *target_point;
			approach_point->binding_index = NONE;
		}
		result = true;
	}
	return result;
}
