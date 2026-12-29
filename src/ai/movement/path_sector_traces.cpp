// @flags /O2 /arch:SSE /Gr
/* Traces a straight line across pathfinding sectors (patches of ground) to see how far an actor can walk and what
   is in the way. Start at path_trace_sectors, which follows a single line. path_trace_horizontal_segment,
   path_is_segment_blocked and path_find_reachable_sector call it for the line between two points.
   avoidance_trace_clearance also tests both sides of a route as wide as the actor and the obstacles on it.
   path_probe_ground_along_axis and path_find_sector_below find the sector under a point.
   line_plane_intersection_parameter computes where a line crosses a plane. */

#include "collision_flags.h"
#include "collision_result.h"
#include "actor_path_maneuvers.h"
#include "path_point_positions.h"
#include "real_math_types.h"
#include "vector2f_products.h"
#include "globals.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "path.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "path_obstacles_and_smoothing.h"
#include "collision_queries.h"
#include "path_node_bindings.h"

/* Distances and tolerances for sector traces, plane intersections and ground probes. */
#define k_trace_initial_distance -0.1f
#define k_trace_backward_step_limit -0.1
#define k_trace_crossing_limit 200
#define k_trace_minimum_direction_length 1e-5
#define k_trace_distance_epsilon 0.0001
#define k_trace_target_overshoot_tolerance 0.01
#define k_plane_parallel_dot_tolerance 0.01
#define k_ground_probe_start_height 0.5f
#define k_ground_probe_displacement -4.0f

// Returns the dot product of the point's x and y with the vector.
static inline real dot_product2d(point3f const *point, vector2f const *vector)
{
	return point->x * vector->i + point->y * vector->j;
}

// Writes the horizontal vector from start to end.
static inline void vector2d_from_points3d(point3f const *start, point3f const *end, vector2f *difference)
{
	difference->i = end->x - start->x;
	difference->j = end->y - start->y;
}

// Writes the point displaced by distance times the vector.
static inline void point_from_line2d(point2f const *point, vector2f const *vector, real distance, point2f *result)
{
	result->x = vector->i * distance + point->x;
	result->y = vector->j * distance + point->y;
}

/* Starts an iterator over the edges of a sector. With include_links set, it visits the edges of the sector's links
   of type _pathfinding_link_edge, which lead to other sectors, before those of the sector boundary. */
__forceinline void edge_iterator_new(s_edge_iterator *iterator, s_pathfinding_data const *pathfinding,
	long sector_index, bool include_links)
{
	long first_edge = pathfinding->sectors[sector_index].first_edge;
	s_pathfinding_sector const *sector = &pathfinding->sectors[sector_index];

	iterator->next_edge_index = (word)first_edge;
	iterator->first_edge_index = (word)first_edge;
	iterator->sector_index = sector_index;
	iterator->edge_index = (word)NONE;
	iterator->vertex = iterator->link_index = NONE;
	iterator->pathfinding = pathfinding;
	iterator->next_link_index = include_links && pathfinding->link_count > 0 ? sector->first_link_index : NONE;
	iterator->count = 0;
}

/* Returns true if the trace line crosses this edge on the way out of the sector, even if the edge blocks the way.
   Writes the crossing point and whether the way is blocked. The edge runs from point0 to point1.
   on_second_side is true if the sector is the edge's second side (s_edge_iterator).
   distance0 and distance1 are the signed projections of the endpoints relative to the origin
   onto the line's left normal. The normal need not have unit length.
   An exit has distance0 <= 0 <= distance1.
   result->sector_index is the sector being left. If supplied, next_sector_index receives
   the sector beyond the edge. The crossing point keeps the origin's height. */
// @retail 0x26c380
inline bool path_trace_edge_crossing(s_pathfinding_data const *pathfinding, point3f const *origin, bool on_second_side,
	long sector_index, long edge_index, vector3f const *direction, long *next_sector_index,
	real distance0, real distance1, point3f const *point0, point3f const *point1,
	s_path_trace_result *result)
{
	bool crossed = false;

	if (distance1 >= 0.0f && distance0 <= 0.0f)
	{
		s_pathfinding_edge const *edge = &pathfinding->edges[edge_index];
		long next_sector = edge->sector_indices[!on_second_side];
		vector2f edge_vector;
		vector2f offset;
		real denominator;

		// The actor needs intact, walkable ground beyond the edge.
		if (next_sector == NONE || next_sector == (word)NONE)
		{
			result->blocked = true;
		}
		else
		{
			s_pathfinding_sector const *sector = &pathfinding->sectors[next_sector];

			result->blocked = !(sector->flags & k_pathfinding_sector_walkable_flag) ||
				((sector->flags & k_pathfinding_sector_breakable_flag) && pathfinding_sector_has_broken_surface(pathfinding, sector));
		}
		result->sector_index = sector_index;
		result->edge_index = edge_index;
		// The trace meets the edge in the horizontal plane.
		vector2d_from_points3d(point1, point0, &edge_vector);
		vector2d_from_points3d(point1, origin, &offset);
		// The 2D operations use the x and y components of the 3D direction and origin.
		denominator = cross_product2d((vector2f const *)direction, &edge_vector);
		if (denominator != 0.0f)
		{
			result->distance = cross_product2d(&edge_vector, &offset) / denominator;
			point_from_line2d((point2f const *)origin, (vector2f const *)direction, result->distance,
				(point2f *)&result->point);
			result->point.z = origin->z;
			result->distance = 0.0f > result->distance ? 0.0f : result->distance;
		}
		else
		{
			// A parallel trace counts as crossing at its origin.
			result->distance = 0.0f;
			result->point = *origin;
		}
		if (next_sector_index)
		{
			*next_sector_index = next_sector;
		}
		crossed = true;
	}
	return crossed;
}

// Traces a straight line across sectors and returns true for a blockage, a missing exit
// or a target missed at the distance limit. The trace runs from the origin to the target
// sector or the distance limit. A crossing more than 0.1 units behind the last one or
// another clear crossing after 201 crossings ends the trace as clear.
// link_exclusions is optional. It holds saved links and an exclusion mask. An edge that requires clearance
// blocks the trace if it is a saved ordinary crossing and its exclusion bit is set.
// @retail 0x26c590
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance,
	s_path_link_exclusions const *link_exclusions, s_path_trace_result *trace)
{
	// A second pointer to the same record, as in the original.
	s_path_trace_result *result = trace;
	bool is_blocked = false;
	long current_sector_index = sector_index;
	short crossing_count = 0;
	s_pathfinding_edge *edge = NULL;

	// Initialize the output as clear up to the requested distance.
	result->blocked = false;
	result->sector_index = NONE;
	result->edge_index = (word)NONE;
	result->distance = distance;
	result->jump_transition_distance = k_real_max;
	result->has_jump_transition = false;
	real last_distance = k_trace_initial_distance;
	if (pathfinding && sector_index != target_sector_index && sector_index >= 0 && sector_index < pathfinding->sector_count)
	{
		// The horizontal normal and the origin define the trace line.
		vector3f line_normal;

		cross3f(g_real_math_up3d, direction, &line_normal);
		if ((real)sqrt(line_normal.i * line_normal.i + line_normal.j * line_normal.j +
			line_normal.k * line_normal.k) > k_trace_minimum_direction_length)
		{
			plane2f trace_line;

			trace_line.n.xy = line_normal.xy;
			trace_line.d = dot_product2d(origin, &trace_line.n);
			long next_sector_index = sector_index;

			// Advance across sectors one edge crossing at a time.
			while (NONE != next_sector_index)
			{
				long previous_sector_index = current_sector_index;
				s_edge_iterator iterator;
				bool is_first_ring_edge = true;
				bool crossed_edge = false;
				real distance1;
				point3f const *point1;

				current_sector_index = next_sector_index;
				next_sector_index = NONE;
				s_pathfinding_sector const *current_sector = &pathfinding->sectors[current_sector_index];

				// Record the first entry into a sector that does not face upward, at the start or across a
				// jump-transition edge. A walking actor uses the distance to prepare a jump before such an edge.
				if (!(current_sector->flags & k_pathfinding_sector_up_positive_z_flag) && !result->has_jump_transition &&
					(edge == NULL || (edge->flags & k_pathfinding_edge_jump_transition_flag)))
				{
					result->has_jump_transition = true;
					result->jump_transition_distance = last_distance;
				}
				if (current_sector_index == target_sector_index)
				{
					break;
				}

				// Walk the edges of the current sector's links and of its boundary to find the exit crossing.
				edge_iterator_new(&iterator, pathfinding, current_sector_index, true);
				// The first edge lookup and the loop use separate references to the iterator pointer
				// to match the original's code.
				s_edge_iterator *first_iterator = &iterator;
				s_edge_iterator *const &kept_first = first_iterator;
				edge = pathfinding_edge_iterator_next(kept_first);
				while (edge)
				{
					bool on_second_side = iterator.on_second_side;
					point3f const *point0;
					real distance0;

					long link_index = iterator.link_index;

					// The edges of links stand alone. Consecutive boundary edges share an endpoint.
					if (link_index != NONE)
					{
						point1 = &pathfinding->vertices[iterator.vertex];
						{
							long entry_vertex;

							if (on_second_side)
							{
								entry_vertex = edge->vertices[1];
							}
							else
							{
								entry_vertex = edge->vertices[0];
							}
							point0 = &pathfinding->vertices[entry_vertex];
						}
						distance0 = dot_product2d(point0, &trace_line.n) - trace_line.d;
						distance1 = dot_product2d(point1, &trace_line.n) - trace_line.d;
					}
					else
					{
						if (is_first_ring_edge)
						{
							if (on_second_side)
							{
								point0 = &pathfinding->vertices[edge->vertices[1]];
							}
							else
							{
								point0 = &pathfinding->vertices[edge->vertices[0]];
							}
							distance0 = dot_product2d(point0, &trace_line.n) - trace_line.d;
							is_first_ring_edge = false;
						}
						else
						{
							distance0 = distance1;
							point0 = point1;
						}
						point1 = &pathfinding->vertices[iterator.vertex];
						distance1 = dot_product2d(point1, &trace_line.n) - trace_line.d;
					}

					// Skip a clear crossing back into the sector we just left.
					crossed_edge = path_trace_edge_crossing(pathfinding, origin, on_second_side, current_sector_index,
						iterator.edge_index, direction, &next_sector_index, distance0, distance1, point0, point1, result);
					if (crossed_edge)
					{
						if (result->blocked || next_sector_index != previous_sector_index)
						{
							// Stop a trace that doubles back.
							if (result->distance - last_distance < k_trace_backward_step_limit && crossing_count > 0)
							{
								is_blocked = false;
								goto finish;
							}
							last_distance = result->distance;

							// More than 0.0001 units past the limit, accept the target sector
							// only if it starts less than 0.01 units past the limit. A miss
							// reports distance zero but leaves the point at the requested end.
							if (result->distance - distance > k_trace_distance_epsilon)
							{
								if (target_sector_index != NONE && target_sector_index != result->sector_index)
								{
									if (next_sector_index == target_sector_index &&
										result->distance - distance < k_trace_target_overshoot_tolerance)
									{
										result->blocked = false;
										result->sector_index = next_sector_index;
										result->edge_index = (word)NONE;
										result->distance = distance;
										point_offset_along_vector(origin, direction, distance, &result->point);
										is_blocked = false;
										goto done;
									}
									else
									{
										result->distance = 0.0f;
										result->blocked = true;
										result->edge_index = (word)NONE;
										point_offset_along_vector(origin, direction, distance, &result->point);
										is_blocked = true;
										goto done;
									}
								}
								else
								{
									result->blocked = false;
									result->edge_index = (word)NONE;
									result->distance = distance;
									point_offset_along_vector(origin, direction, distance, &result->point);
									is_blocked = false;
									goto done;
								}
							}

							// A blocked sector or excluded edge takes precedence over the crossing limit.
							if (result->blocked)
							{
								is_blocked = true;
								goto done;
							}
							if (link_exclusions && (edge->flags & k_pathfinding_edge_requires_clearance_flag) &&
								path_edge_is_excluded(iterator.edge_index, link_exclusions))
							{
								result->blocked = is_blocked = true;
								goto done;
							}
							if (crossing_count > k_trace_crossing_limit)
							{
								is_blocked = false;
								goto finish;
							}
							++crossing_count;
							break;
						}
						crossed_edge = false;
					}

					s_edge_iterator *iterator_pointer = &iterator;
					s_edge_iterator *const &kept_iterator = iterator_pointer;
					edge = pathfinding_edge_iterator_next(kept_iterator);
				}

				// No usable exit was found, so the trace stops in this sector.
				if (!crossed_edge)
				{
					result->sector_index = current_sector_index;
					result->blocked = true;
					result->edge_index = (word)NONE;
					result->distance = distance;
					point_offset_along_vector(origin, direction, distance, &result->point);
					is_blocked = true;
					goto done;
				}
			}
		}
	}
finish:
	// A clear trace ends at the requested distance, even on an early exit.
	result->blocked = false;
	result->edge_index = (word)NONE;
	result->sector_index = current_sector_index;
	result->distance = distance;
	point_offset_along_vector(origin, direction, distance, &result->point);
done:
	return is_blocked;
}

// Returns true if it writes the signed multiplier of direction that takes point to the plane.
// Returns false and leaves the parameter untouched when the direction has little component
// along the plane normal.
// @retail 0x26d370
bool line_plane_intersection_parameter(point3f const *point, vector3f const *direction, plane3f const *plane, real *parameter)
{
	bool result = true;
	real denominator = dot3f(direction, &plane->n);
	if (fabs(denominator) > k_plane_parallel_dot_tolerance)
	{
		*parameter = -(plane_distance_to_point(plane, point) / denominator);
	}
	else
	{
		result = false;
	}
	return result;
}

/* Normalizes a vector in place and returns its original length. A vector shorter than 0.0001
   stays unchanged and gives 0. Keep the volatile read of the j component. */
PRIVATE inline real trace_normalize_direction(vector3f *vector)
{
	real distance = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
	if (!(fabs(distance) < k_real_math_minimum_length))
	{
		real scale = 1.0f / distance;
		vector->i = scale * vector->i;
		vector->j = ((vector3f volatile *)vector)->j * scale;
		vector->k = vector->k * scale;
	}
	else
	{
		distance = 0.0f;
	}
	return distance;
}

// Traces between two path points along the ground plane and returns true if the trace
// is blocked, including when it misses the target sector at the distance limit.
// Uses the stored x and y coordinates without converting them to world space.
// The result point keeps the start point's height.
// @retail 0x26c4e0
bool path_trace_horizontal_segment(s_pathfinding_data *pathfinding, s_path_node_position const *start, long sector_index,
	s_path_node_position const *end, long target_sector_index, long link_exclusions, s_path_trace_result *trace)
{
	point3f const *origin = &start->point;
	point3f const *target = &end->point;
	vector3f direction;
	direction.i = target->x - origin->x;
	direction.j = target->y - origin->y;
	direction.k = 0.0f;
	real distance = trace_normalize_direction(&direction);
	return path_trace_sectors(pathfinding, origin, sector_index, target_sector_index,
		&direction, distance, (s_path_link_exclusions const *)link_exclusions, trace);
}

// Returns true if the sector trace from origin to target is blocked.
// Uses the full 3D distance and direction. Segments too short to normalize count as clear.
// @retail 0x26cbe0
bool path_is_segment_blocked(s_pathfinding_data const *pathfinding, point3f const *origin,
	point3f const *target, long sector_index, long target_sector_index,
	s_path_link_exclusions const *link_exclusions)
{
	vector3f direction;
	vector3d_from_points3d(origin, target, &direction);
	real distance = normalize3d(&direction);
	if (distance > 0.0f)
	{
		s_path_trace_result trace;
		return path_trace_sectors(pathfinding, origin, sector_index, target_sector_index,
			&direction, distance, link_exclusions, &trace);
	}
	return false;
}

// Returns true if the route is blocked. Records the nearest blocking edge or obstacle when there is one.
// A missing start sector always blocks. Unless skip_edge_checks is set, the start must face upward and
// the trace tests the center and both sides for edges. A side hit counts only if the center or the way
// from the hit to the end is blocked.
// A rejected start or a center trace that finds no exit or misses its target can block the route
// without identifying an edge or obstacle.
// With ignore_flagged set, obstacles marked to be ignored on a retry do not count.
// @retail 0x26ccb0
bool __stdcall avoidance_trace_clearance(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
	short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
	real radius, real distance, bool skip_edge_checks, bool stop_at_goal, bool ignore_flagged,
	s_path_link_exclusions const *link_exclusions, s_avoidance_trace *trace)
{
	// Initialize the output and reject an invalid starting sector.
	bool is_blocked = false;
	trace->distance = distance;
	trace->sector = NONE;
	trace->edge = k_pathfinding_invalid_index;
	trace->obstacle = NONE;
	trace->group = NONE;
	if (sector == NONE || sector == k_pathfinding_invalid_index)
	{
		return true;
	}

	// stop_at_goal discounts hits in the final radius, except a blocked center trace that
	// stops outside the requested target sector.
	real limit = stop_at_goal ? distance - radius : distance;
	point3f start = {origin->x, origin->y, 0.0f};
	vector3f forward = {direction->x, direction->y, 0.0f};
	s_path_trace_result lateral_trace;
	s_path_trace_result side_trace;
	s_path_trace_result center_trace;
	if (!skip_edge_checks)
	{
		// Trace the center line across pathfinding sectors from an upward-facing start.
		if (!(pathfinding->sectors[sector].flags & k_pathfinding_sector_up_positive_z_flag))
		{
			return true;
		}
		point3f end;
		point_offset_along_vector(&start, &forward, distance, &end);
		if (path_trace_sectors(pathfinding, &start, sector, target_sector, &forward, distance, link_exclusions,
			&center_trace) &&
			(center_trace.distance < limit || (target_sector != NONE && center_trace.sector_index != target_sector)))
		{
			is_blocked = true;
			trace->distance = center_trace.distance;
			trace->edge = center_trace.edge_index;
		}

		// Trace the left edge of the route. It starts one radius to the left of the start, or closer if a sector edge
		// blocks the way there.
		vector3f lateral = {0.0f - direction->y, direction->x, 0.0f};
		path_trace_sectors(pathfinding, &start, sector, NONE, &lateral, radius, NULL, &lateral_trace);
		if (path_trace_sectors(pathfinding, &lateral_trace.point, lateral_trace.sector_index, NONE, &forward,
			trace->distance, link_exclusions, &side_trace) &&
			side_trace.distance < trace->distance && side_trace.distance < limit &&
			(center_trace.blocked || path_is_segment_blocked(pathfinding, &side_trace.point, &end,
				side_trace.sector_index, target_sector, link_exclusions)))
		{
			is_blocked = true;
			trace->distance = side_trace.distance;
			trace->edge = side_trace.edge_index;
		}

		// Repeat the side trace on the right edge of the route, which starts closer in the same case.
		lateral.i *= -1.0f;
		lateral.j *= -1.0f;
		lateral.k *= -1.0f;
		path_trace_sectors(pathfinding, &start, sector, NONE, &lateral, radius, NULL, &lateral_trace);
		if (path_trace_sectors(pathfinding, &lateral_trace.point, lateral_trace.sector_index, NONE, &forward,
			trace->distance, link_exclusions, &side_trace) &&
			side_trace.distance < trace->distance && side_trace.distance < limit &&
			(center_trace.blocked || path_is_segment_blocked(pathfinding, &side_trace.point, &end,
				side_trace.sector_index, target_sector, link_exclusions)))
		{
			is_blocked = true;
			trace->distance = side_trace.distance;
			trace->edge = side_trace.edge_index;
		}
	}

	// Test circular obstacles for a hit nearer than any blocking sector edge.
	if (obstacles)
	{
		s_obstacle_hit obstacle;
		if (obstacle_list_cast_ray(obstacles, ignored_obstacle, origin, direction, radius, distance, ignore_flagged, &obstacle) &&
			obstacle.distance < trace->distance && obstacle.distance < limit)
		{
			is_blocked = true;
			trace->distance = obstacle.distance;
			trace->edge = k_pathfinding_invalid_index;
			trace->obstacle = obstacle.index;
			trace->group = obstacle.group;
		}
	}

	// Resolve the ending sector along the center line at the reported distance.
	path_trace_sectors(pathfinding, &start, sector, target_sector, &forward, trace->distance, link_exclusions,
		&center_trace);
	trace->sector = center_trace.sector_index;
	return is_blocked;
}

// Returns true if the horizontal path to the target is clear and writes the ending sector to output_sector.
// An invalid start sector counts as reachable. A blocked path leaves output_sector unchanged.
// @retail 0x26d290
bool path_find_reachable_sector(point3f const *origin, point3f const *target, long sector_index, long *output_sector)
{
	vector3f direction;
	direction.i = target->x - origin->x;
	direction.j = target->y - origin->y;
	direction.k = 0.0f;
	real distance = trace_normalize_direction(&direction);
	bool result;
	if (distance > 0.0f)
	{
		// The current pathfinding lookup stays expanded to match the original code.
		s_structure_bsp_tag *structure = g_loaded_level_section;
		s_pathfinding_data *pathfinding = NULL;
		if (structure->pathfinding_count > 0)
		{
			pathfinding = structure->pathfinding;
		}
		s_path_trace_result trace;
		result = !path_trace_sectors(pathfinding, origin, sector_index, NONE,
			&direction, distance, NULL, &trace);
		if (result)
		{
			*output_sector = trace.sector_index;
		}
	}
	else
	{
		result = true;
		*output_sector = sector_index;
	}
	return result;
}

// Finds the sector under a point, looking down along the supplied up axis, and returns it or NONE.
// Casts four units down from half a unit above the point. The sector lookup uses the ray start.
// collision is required and receives the collision result. The optional ground_point_out receives the
// hit in object node coordinates when possible, otherwise in world space, or the original point on a miss.
// @retail 0x26d100
long path_probe_ground_along_axis(vector3f const *up, point3f const *point, s_path_node_position *ground_point_out, s_collision_test_result *collision)
{
	long sector_index = NONE;
	point3f start;
	start.x = up->i * k_ground_probe_start_height + point->x;
	start.y = up->j * k_ground_probe_start_height + point->y;
	start.z = up->k * k_ground_probe_start_height + point->z;
	vector3f direction;
	direction.i = up->i * k_ground_probe_displacement;
	direction.j = up->j * k_ground_probe_displacement;
	direction.k = up->k * k_ground_probe_displacement;
	s_collision_test_result *hit = collision;
	s_path_node_position *output = ground_point_out;
	if (collision_trace_line(k_collision_pathfinding_mask, &start, &direction, NONE, NONE, collision))
	{
		// The BSP key identifies the part of the collision model hit. The sector lookup needs
		// the whole key. Only the binding lookup takes its low byte.
		sector_index = pathfinding_find_contact_sector(hit->geometry_instance_index,
			hit->surface_index, hit->struck_object_index, hit->bsp_key, &start);
		if (output)
		{
			if (hit->struck_object_index == NONE)
			{
				output->point = hit->point;
				output->binding_index = NONE;
			}
			else
			{
				short node_binding_index = path_get_object_node_binding_index(hit->struck_object_index, hit->bsp_key);
				if (node_binding_index == NONE)
				{
					output->point = hit->point;
					output->binding_index = node_binding_index;
				}
				else if (path_node_point_from_world(node_binding_index, &hit->point, &output->point))
				{
					output->binding_index = node_binding_index;
				}
				else
				{
					output->point = hit->point;
					output->binding_index = NONE;
				}
			}
		}
	}
	else if (output)
	{
		output->point = *point;
		output->binding_index = NONE;
	}
	return sector_index;
}

// Finds the sector hit by a downward probe starting half a unit above the point, or NONE.
// The optional output receives a path point for the hit or the original point on a miss.
// The third parameter is unused.
// @retail 0x26d0e0
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, s_pathfinding_data const *unused)
{
	s_collision_test_result collision;
	// The address of the unused third argument is taken to match the original's code.
	s_pathfinding_data const *const *unused_reference = &unused;
	(void)unused_reference;
	collision.material_type = NONE;
	return path_probe_ground_along_axis(g_real_math_up3d, point, output, &collision);
}
