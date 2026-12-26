// @flags /O2 /arch:SSE /Gr
/* Traces along a straight line across the sectors of the pathfinding data, edge by edge: whether an actor can
   walk from one point to another, how far, and what is in the way. Also finds the sector under a point. */

#include "collision_flags.h"
#include "collision_result.h"
#include "base_definitions.h"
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
#include "vocalization_selection.h"

/* Sector flags tested during ground traces (s_pathfinding_node::flags). */
#define k_sector_walkable_flag 1
#define k_sector_breakable_flag 2
#define k_sector_faces_up_flag 0x10

/* Edge flags tested during ground traces (s_sector_edge::flags). */
#define k_edge_excludable_flag 0x80
#define k_edge_jump_transition_flag 0x200

/* Invalid sector or edge index sentinel for sector traces. */
enum
{
	k_pathfinding_invalid_index = 0xffff
};

/* Distances and tolerances for sector traces, plane intersections and ground probes. */
#define k_maximum_real 3.4028235e38f
#define k_trace_initial_distance -0.1f
#define k_trace_minimum_direction_length 1e-5
#define k_trace_distance_epsilon 0.0001
#define k_trace_target_overshoot_tolerance 0.01
#define k_plane_parallel_dot_tolerance 0.01
#define k_minimum_vector_length 0.0001f
#define k_ground_probe_start_height 0.5f

/* An edge as the traces read it. Bits of flags: 7 a path location can leave the edge out, 9 crossing it into
   a sector that does not face up is noted as the jump transition. sectors are those on its two sides. */
struct s_sector_edge
{
	word vertices[2];
	word flags;
	word unknown06;
	word next_edges[2];
	word sectors[2];
};

struct plane2f
{
	vector2f n;
	real d;
};

static inline real dot_product2d(point3f const *point, vector2f const *vector)
{
	return point->x * vector->i + point->y * vector->j;
}

static inline void vector2d_from_points3d(point3f const *p0, point3f const *p1, vector2f *out)
{
	out->i = p1->x - p0->x;
	out->j = p1->y - p0->y;
}

static inline real magnitude3d(vector3f const *v)
{
	return (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
}

static inline void point3d_add_scaled_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

static inline void point_from_line2d(point2f const *point, vector2f const *vector, real t, point2f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
}

/* With surfaces set, the iterator visits edges from type 0 records before the sector boundary. */
__forceinline void edge_iterator_new(s_edge_iterator *iterator, s_pathfinding_data const *pathfinding,
	long sector_index, bool surfaces)
{
	long first_edge = pathfinding->nodes[sector_index].first_edge;
	s_pathfinding_node const *sector = &pathfinding->nodes[sector_index];

	iterator->next_edge_index = (word)first_edge;
	iterator->first_edge_index = (word)first_edge;
	iterator->surface = sector_index;
	iterator->edge_index = (word)NONE;
	iterator->vertex = iterator->previous_surface_index = NONE;
	iterator->pathfinding = (s_pathfinding_edges_view const *)pathfinding;
	iterator->surface_index = surfaces && pathfinding->surface_count > 0 ? sector->first_surface : NONE;
	iterator->count = 0;
}

/* Where the trace crosses an edge of a sector, if the edge's two ends (point0, point1) lie on either side of
   the trace's line (distance0 <= 0 <= distance1): the sector beyond the edge, whether the trace is blocked
   there, and the point and distance along the trace. */
// @retail 0x26c380
inline bool path_trace_edge_crossing(s_pathfinding_data const *pathfinding, point3f const *origin, bool forward,
	long sector_index, long edge_index, vector3f const *direction, long *next_sector_index,
	real distance0, real distance1, point3f const *point0, point3f const *point1,
	s_sector_trace_result *result)
{
	bool crossed = false;

	if (distance1 >= 0.0f && distance0 <= 0.0f)
	{
		s_sector_edge const *edge = &((s_sector_edge const *)pathfinding->edges)[edge_index];
		long next_sector = edge->sectors[!forward];
		vector2f edge_vector;
		vector2f offset;
		real denominator;

		if (next_sector == NONE || next_sector == (word)NONE)
		{
			result->blocked = true;
		}
		else
		{
			s_pathfinding_node const *sector = &pathfinding->nodes[next_sector];

			result->blocked = !(sector->flags & k_sector_walkable_flag) ||
				((sector->flags & k_sector_breakable_flag) && pathfinding_sector_has_broken_surface(pathfinding, sector));
		}
		result->sector_index = sector_index;
		result->edge_index = edge_index;
		vector2d_from_points3d(point1, point0, &edge_vector);
		vector2d_from_points3d(point1, origin, &offset);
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

// Returns true if blocked while crossing sectors toward the target or distance limit. A crossing
// more than 0.1 units behind the last one or another clear crossing after 201 crossings ends the
// trace as clear.
// @retail 0x26c590
bool path_trace_sectors(s_pathfinding_data const *pathfinding, point3f const *origin, long sector_index,
	long target_sector_index, vector3f const *direction, real distance, s_path_location const *location,
	s_path_trace_result *trace)
{
	s_sector_trace_result *result = (s_sector_trace_result *)trace;
	bool is_blocked = false;
	long current_sector_index = sector_index;
	short crossing_count = 0;
	s_pathfinding_edge *edge = NULL;

	// Initialize the output as clear up to the requested distance.
	result->blocked = false;
	result->sector_index = NONE;
	result->edge_index = (word)NONE;
	result->distance = distance;
	result->jump_transition_distance = k_maximum_real;
	result->has_jump_transition = false;
	real last_distance = k_trace_initial_distance;
	if (pathfinding && sector_index != target_sector_index && sector_index >= 0 && sector_index < pathfinding->node_count)
	{
		// Build the 2D trace line from the horizontal normal of the direction.
		vector3f line_normal;

		cross3f(g_real_math_up3d, direction, &line_normal);
		if ((real)sqrt(line_normal.i * line_normal.i + line_normal.j * line_normal.j + line_normal.k * line_normal.k) > k_trace_minimum_direction_length)
		{
			plane2f trace_line;

			trace_line.n = *(vector2f const *)&line_normal;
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
				s_pathfinding_node const *current_sector = &pathfinding->nodes[current_sector_index];

				// Record the first entry into a non-upward sector, at the start or across a jump-transition edge.
				if (!(current_sector->flags & k_sector_faces_up_flag) && !result->has_jump_transition &&
					(edge == NULL || (((s_sector_edge const *)edge)->flags & k_edge_jump_transition_flag)))
				{
					result->has_jump_transition = true;
					result->jump_transition_distance = last_distance;
				}
				if (current_sector_index == target_sector_index)
				{
					break;
				}
				// Walk the current sector's surface and boundary edges to find the exit crossing.
				edge_iterator_new(&iterator, pathfinding, current_sector_index, true);
				// Written this way to match the original's code.
				s_edge_iterator *first_iterator = &iterator;
				s_edge_iterator *const &kept_first = first_iterator;
				edge = pathfinding_edge_iterator_next(kept_first);
				while (edge)
				{
					bool forward = iterator.forward;
					point3f const *point0;
					real distance0;

					long previous_surface_index = iterator.previous_surface_index;

					if (previous_surface_index != NONE)
					{
						point1 = &pathfinding->vertices[iterator.vertex];
						{
							long entry_vertex;

							if (forward)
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
							if (forward)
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
					crossed_edge = path_trace_edge_crossing(pathfinding, origin, forward, current_sector_index, iterator.edge_index,
						direction, &next_sector_index, distance0, distance1, point0, point1, result);
					if (crossed_edge)
					{
						if (result->blocked || next_sector_index != previous_sector_index)
						{
							// Stop as clear if a later crossing moves more than 0.1 units backward.
							if (result->distance - last_distance < -0.1 && crossing_count > 0)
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
										point3d_add_scaled_vector(origin, direction, distance, &result->point);
										is_blocked = false;
										goto done;
									}
									else
									{
										result->distance = 0.0f;
										result->blocked = true;
										result->edge_index = (word)NONE;
										point3d_add_scaled_vector(origin, direction, distance, &result->point);
										is_blocked = true;
										goto done;
									}
								}
								else
								{
									result->blocked = false;
									result->edge_index = (word)NONE;
									result->distance = distance;
									point3d_add_scaled_vector(origin, direction, distance, &result->point);
									is_blocked = false;
									goto done;
								}
							}
							// Stop as blocked on a blocked sector or excluded edge, or as clear after 201 crossings.
							if (result->blocked)
							{
								is_blocked = true;
								goto done;
							}
							if (location && (((s_sector_edge const *)edge)->flags & k_edge_excludable_flag) &&
								path_location_has_blocked_edge(iterator.edge_index, location))
							{
								result->blocked = is_blocked = true;
								goto done;
							}
							if (crossing_count > 200)
							{
								is_blocked = false;
								goto finish;
							}
							++crossing_count;
							break;
						}
						crossed_edge = false;
					}
					// Written this way to match the original's code.
					s_edge_iterator *iterator_pointer = &iterator;
					s_edge_iterator *const &kept_iterator = iterator_pointer;
					edge = pathfinding_edge_iterator_next(kept_iterator);
				}
				// No edge crossed the trace line; report the trace blocked in this sector.
				if (!crossed_edge)
				{
					result->sector_index = current_sector_index;
					result->blocked = true;
					result->edge_index = (word)NONE;
					result->distance = distance;
					point3d_add_scaled_vector(origin, direction, distance, &result->point);
					is_blocked = true;
					goto done;
				}
			}
		}
	}
finish:
	// Clear trace: report the final sector at the requested distance.
	result->blocked = false;
	result->edge_index = (word)NONE;
	result->sector_index = current_sector_index;
	result->distance = distance;
	point3d_add_scaled_vector(origin, direction, distance, &result->point);
done:
	return is_blocked;
}

// Returns false if the absolute dot product with the plane normal is at most 0.01.
// @retail 0x26d370
bool line_plane_intersection_parameter(point3f const *point, vector3f const *direction, plane3f const *plane, real *distance)
{
	bool result = true;
	real denominator = dot3f(direction, &plane->n);
	if (fabs(denominator) > k_plane_parallel_dot_tolerance)
	{
		*distance = -(plane_distance_to_point(plane, point) / denominator);
	}
	else
	{
		result = false;
	}
	return result;
}

/* Normalizes a vector in place and returns its length, or 0 when that is below 0.0001.
   Written this way to match the original's code. */
PRIVATE inline real trace_normalize_direction(vector3f *vector)
{
	real distance = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
	if (!(fabs(distance) < k_minimum_vector_length))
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

struct s_path_node_position;

// Traces between two path points along the ground plane, without regard to their heights or to the object
// nodes they may be relative to. True when something is in the way.
// @retail 0x26c4e0
bool path_trace_horizontal_segment(s_pathfinding_data *pathfinding, s_path_node_position const *start, long sector_index,
	s_path_node_position const *end, long target_sector_index, long location, s_path_trace_result *trace)
{
	point3f const *origin = (point3f const *)start;
	point3f const *target = (point3f const *)end;
	vector3f direction;
	direction.i = target->x - origin->x;
	direction.j = target->y - origin->y;
	direction.k = 0.0f;
	real distance = trace_normalize_direction(&direction);
	return path_trace_sectors(pathfinding, origin, sector_index, target_sector_index,
		&direction, distance, (s_path_location const *)location, trace);
}

// A zero-length segment is clear. Otherwise the trace uses the full 3D distance and direction.
// @retail 0x26cbe0
bool path_is_segment_blocked(s_pathfinding_data const *pathfinding, point3f const *origin,
	point3f const *target, long sector_index, long target_sector_index,
	s_path_location const *location)
{
	vector3f direction;
	vector3d_from_points3d(origin, target, &direction);
	real distance = normalize3d(&direction);
	if (distance > 0.0f)
	{
		s_path_trace_result trace;
		return path_trace_sectors(pathfinding, origin, sector_index, target_sector_index,
			&direction, distance, location, &trace);
	}
	return false;
}

struct s_obstacle_list;
struct s_obstacle_hit
{
	real distance;
	short index;
	short group;
};

/* The trace records the blocking edge (0xffff for none) or obstacle and its group.
   The sector comes from the center line at the reported distance. */
struct s_avoidance_trace
{
	real distance;
	long sector;
	long edge;
	short obstacle;
	short group;
};

// Finds the nearest blocking edge or obstacle across the width of the route. A missing start sector
// always blocks. Unless skip_edge_checks is set, also require an upward-facing start and test the
// center and both sides for edges. A side hit counts only if the center or the way from the hit to
// the end is blocked.
// @retail 0x26ccb0
bool __stdcall avoidance_trace_clearance(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
	short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
	real radius, real distance, bool skip_edge_checks, bool stop_at_goal, bool ignore_flagged,
	s_path_location const *location, s_avoidance_trace *trace)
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
	s_sector_trace_result lateral_trace;
	s_sector_trace_result side_trace;
	s_sector_trace_result center_trace;
	if (!skip_edge_checks)
	{
		// Trace the center line across pathfinding sectors from an upward-facing start.
		if (!(pathfinding->nodes[sector].flags & k_sector_faces_up_flag))
		{
			return true;
		}
		point3f end;
		point3d_add_scaled_vector(&start, &forward, distance, &end);
		if (path_trace_sectors(pathfinding, &start, sector, target_sector, &forward, distance, location,
			(s_path_trace_result *)&center_trace) &&
			(center_trace.distance < limit || (target_sector != NONE && center_trace.sector_index != target_sector)))
		{
			is_blocked = true;
			trace->distance = center_trace.distance;
			trace->edge = center_trace.edge_index;
		}
		// Trace the left edge of the route offset by radius.
		vector3f lateral = {0.0f - direction->y, direction->x, 0.0f};
		path_trace_sectors(pathfinding, &start, sector, NONE, &lateral, radius, NULL, (s_path_trace_result *)&lateral_trace);
		if (path_trace_sectors(pathfinding, &lateral_trace.point, lateral_trace.sector_index, NONE, &forward,
			trace->distance, location, (s_path_trace_result *)&side_trace) &&
			side_trace.distance < trace->distance && side_trace.distance < limit &&
			(center_trace.blocked || path_is_segment_blocked(pathfinding, &side_trace.point, &end, side_trace.sector_index, target_sector, location)))
		{
			is_blocked = true;
			trace->distance = side_trace.distance;
			trace->edge = side_trace.edge_index;
		}
		// Repeat the side trace on the right edge of the route.
		lateral.i *= -1.0f;
		lateral.j *= -1.0f;
		lateral.k *= -1.0f;
		path_trace_sectors(pathfinding, &start, sector, NONE, &lateral, radius, NULL, (s_path_trace_result *)&lateral_trace);
		if (path_trace_sectors(pathfinding, &lateral_trace.point, lateral_trace.sector_index, NONE, &forward,
			trace->distance, location, (s_path_trace_result *)&side_trace) &&
			side_trace.distance < trace->distance && side_trace.distance < limit &&
			(center_trace.blocked || path_is_segment_blocked(pathfinding, &side_trace.point, &end, side_trace.sector_index, target_sector, location)))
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
	path_trace_sectors(pathfinding, &start, sector, target_sector, &forward, trace->distance, location,
		(s_path_trace_result *)&center_trace);
	trace->sector = center_trace.sector_index;
	return is_blocked;
}

/* The current structure supplies the pathfinding data for ground traces. */
struct s_trace_structure_view
{
	byte unknown00[0xc4];
	long count;
	s_pathfinding_data *pathfinding;
};

// Whether nothing is in the way to the target along the ground plane. output_sector then gets the sector that
// the way ends in.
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
		s_trace_structure_view *structure = (s_trace_structure_view *)g_loaded_level_section;
		s_pathfinding_data *pathfinding = NULL;
		if (structure->count > 0)
		{
			pathfinding = structure->pathfinding;
		}
		s_path_trace_result trace;
		result = !path_trace_sectors(pathfinding, origin, sector_index, NONE,
			&direction, distance, NULL, &trace);
		if (result)
		{
			*output_sector = ((s_sector_trace_result *)&trace)->sector_index;
		}
	}
	else
	{
		result = true;
		*output_sector = sector_index;
	}
	return result;
}

/* The ground lookup reads the hit point and surface identifiers from this collision result. */
struct s_path_collision
{
	long type;
	real fraction;
	point3f point;
	byte field_14[0x3c - 0x14];
	long structure_index;
	long object_index;
	long field_44;
	long node_index;
	long field_4c;
	long surface_index;
	long field_54;
};

struct s_path_node_point
{
	point3f point;
	short output_index;
	short field_e;
};

// Casts four units down from half a unit above the point along the supplied axis. Returns the contact
// sector or NONE. The sector lookup uses the ray start. The optional third argument receives the
// hit in object node coordinates when possible, otherwise in world space, or the original point on a miss.
// @retail 0x26d100
long path_probe_ground_along_axis(vector3f const *up, point3f const *point, long *point_out, s_collision_test_result *collision)
{
	long sector_index = NONE;
	point3f start;
	start.x = up->i * k_ground_probe_start_height + point->x;
	start.y = up->j * k_ground_probe_start_height + point->y;
	start.z = up->k * k_ground_probe_start_height + point->z;
	vector3f direction;
	direction.i = up->i * -4.0f;
	direction.j = up->j * -4.0f;
	direction.k = up->k * -4.0f;
	s_path_collision *hit = (s_path_collision *)collision;
	s_path_node_point *output = (s_path_node_point *)point_out;
	if (collision_trace_line(k_collision_pathfinding_mask, &start, &direction, NONE, NONE, collision))
	{
		sector_index = pathfinding_find_contact_sector(hit->structure_index, hit->surface_index, hit->object_index,
			hit->node_index, &start);
		if (output)
		{
			if (hit->object_index == NONE)
			{
				output->point = hit->point;
				output->output_index = NONE;
			}
			else
			{
				short node_binding_index = path_get_object_node_index(hit->object_index, hit->node_index);
				if (node_binding_index == NONE)
				{
					output->point = hit->point;
					output->output_index = node_binding_index;
				}
				else if (path_node_point_from_world(node_binding_index, &hit->point, &output->point))
				{
					output->output_index = node_binding_index;
				}
				else
				{
					output->point = hit->point;
					output->output_index = NONE;
				}
			}
		}
	}
	else if (output)
	{
		output->point = *point;
		output->output_index = NONE;
	}
	return sector_index;
}

// Finds the sector straight below a point, with an optional path point for the place of the hit. The third
// parameter is not used.
// @retail 0x26d0e0
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, long unused)
{
	s_collision_test_result collision;
	// Written this way to match the original's code.
	long const *unused_reference = &unused;
	(void)unused_reference;
	collision.material_type = NONE;
	return path_probe_ground_along_axis(g_real_math_up3d, point, (long *)output, &collision);
}
