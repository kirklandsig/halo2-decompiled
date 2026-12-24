// @flags /O2 /arch:SSE /Gr
/* Traces along a straight line across the sectors of the pathfinding data, edge by edge: whether an actor can
   walk from one point to another, how far, and what is in the way. Also finds the sector under a point. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "vector2f_products.h"
#include "globals.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "path.h"
#include "vector_products.h"
#include "normalize3d.h"

bool path_location_has_blocked_edge(long node_index, s_path_location const *location);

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
	bool success = false;

	if (distance1 >= 0.0f && distance0 <= 0.0f)
	{
		s_sector_edge const *edge = &((s_sector_edge const *)pathfinding->edges)[edge_index];
		long next = edge->sectors[!forward];
		vector2f edge_vector;
		vector2f offset;
		real denominator;

		if (next == NONE || next == (word)NONE)
		{
			result->blocked = true;
		}
		else
		{
			s_pathfinding_node const *sector = &pathfinding->nodes[next];

			result->blocked = !(sector->flags & 1) || ((sector->flags & 2) && pathfinding_sector_has_broken_surface(pathfinding, sector));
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
			*next_sector_index = next;
		}
		success = true;
	}
	return success;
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
	bool success = false;
	long current_sector_index = sector_index;
	short count = 0;
	s_pathfinding_edge *edge = NULL;

	result->blocked = false;
	result->sector_index = NONE;
	result->edge_index = (word)NONE;
	result->distance = distance;
	result->jump_transition_distance = 3.4028235e38f;
	result->has_jump_transition = false;
	real last_distance = -0.1f;
	if (pathfinding && sector_index != target_sector_index && sector_index >= 0 && sector_index < pathfinding->node_count)
	{
		vector3f normal;

		cross3f(g_real_math_up3d, direction, &normal);
		if ((real)sqrt(normal.i * normal.i + normal.j * normal.j + normal.k * normal.k) > 1e-5)
		{
			plane2f line;

			line.n = *(vector2f const *)&normal;
			line.d = dot_product2d(origin, &line.n);
			long next_sector_index = sector_index;

			while (NONE != next_sector_index)
			{
				long previous_sector_index = current_sector_index;
				s_edge_iterator iterator;
				bool first = true;
				bool hit = false;
				real distance1;
				point3f const *point1;

				current_sector_index = next_sector_index;
				next_sector_index = NONE;
				s_pathfinding_node const *current_sector = &pathfinding->nodes[current_sector_index];

				if (!(current_sector->flags & 0x10) && !result->has_jump_transition &&
					(edge == 0 || (((s_sector_edge const *)edge)->flags & 0x200)))
				{
					result->has_jump_transition = true;
					result->jump_transition_distance = last_distance;
				}
				if (current_sector_index == target_sector_index)
				{
					break;
				}
				edge_iterator_new(&iterator, pathfinding, current_sector_index, true);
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
								entry_vertex = edge->vertices[1];
							else
								entry_vertex = edge->vertices[0];
							point0 = &pathfinding->vertices[entry_vertex];
						}
						distance0 = dot_product2d(point0, &line.n) - line.d;
						distance1 = dot_product2d(point1, &line.n) - line.d;
					}
					else
					{
						if (first)
						{
							if (forward)
							{
								point0 = &pathfinding->vertices[edge->vertices[1]];
							}
							else
							{
								point0 = &pathfinding->vertices[edge->vertices[0]];
							}
							distance0 = dot_product2d(point0, &line.n) - line.d;
							first = false;
						}
						else
						{
							distance0 = distance1;
							point0 = point1;
						}
						point1 = &pathfinding->vertices[iterator.vertex];
						distance1 = dot_product2d(point1, &line.n) - line.d;
					}
					hit = path_trace_edge_crossing(pathfinding, origin, forward, current_sector_index, iterator.edge_index,
						direction, &next_sector_index, distance0, distance1, point0, point1, result);
					if (hit)
					{
						if (result->blocked || next_sector_index != previous_sector_index)
						{
							if (result->distance - last_distance < -0.1 && count > 0)
							{
								success = false;
								goto finish;
							}
							last_distance = result->distance;
							// More than 0.0001 units past the limit, accept the target sector
							// only if it starts less than 0.01 units past the limit. A miss
							// reports distance zero but leaves the point at the requested end.
							if (result->distance - distance > 0.0001)
							{
								if (target_sector_index != NONE && target_sector_index != result->sector_index)
								{
									if (next_sector_index == target_sector_index && result->distance - distance < 0.01)
									{
										result->blocked = false;
										result->sector_index = next_sector_index;
										result->edge_index = (word)NONE;
										result->distance = distance;
										point3d_add_scaled_vector(origin, direction, distance, &result->point);
										success = false;
										goto done;
									}
									else
									{
										result->distance = 0.0f;
										result->blocked = true;
										result->edge_index = (word)NONE;
										point3d_add_scaled_vector(origin, direction, distance, &result->point);
										success = true;
										goto done;
									}
								}
								else
								{
									result->blocked = false;
									result->edge_index = (word)NONE;
									result->distance = distance;
									point3d_add_scaled_vector(origin, direction, distance, &result->point);
									success = false;
									goto done;
								}
							}
							if (result->blocked)
							{
								success = true;
								goto done;
							}
							if (location && (((s_sector_edge const *)edge)->flags & 0x80) &&
								path_location_has_blocked_edge(iterator.edge_index, location))
							{
								result->blocked = success = true;
								goto done;
							}
							if (count > 200)
							{
								success = false;
								goto finish;
							}
							++count;
							break;
						}
						hit = false;
					}
					s_edge_iterator *iterator_pointer = &iterator;
					s_edge_iterator *const &kept_iterator = iterator_pointer;
					edge = pathfinding_edge_iterator_next(kept_iterator);
				}
				if (!hit)
				{
					result->sector_index = current_sector_index;
					result->blocked = true;
					result->edge_index = (word)NONE;
					result->distance = distance;
					point3d_add_scaled_vector(origin, direction, distance, &result->point);
					success = true;
					goto done;
				}
			}
		}
	}
finish:
	result->blocked = false;
	result->edge_index = (word)NONE;
	result->sector_index = current_sector_index;
	result->distance = distance;
	point3d_add_scaled_vector(origin, direction, distance, &result->point);
done:
	return success;
}

// Returns false if the absolute dot product with the plane normal is at most 0.01.
// @retail 0x26d370
bool line_plane_intersection_parameter(point3f const *point, vector3f const *direction, plane3f const *plane, real *distance)
{
	bool result = true;
	real denominator = dot3f(direction, &plane->n);
	if (fabs(denominator) > 0.01)
		*distance = -(plane_distance_to_point(plane, point) / denominator);
	else
		result = false;
	return result;
}

/* Normalizes a vector in place and returns its length, or 0 when that is below 0.0001.
   Written this way to match the original's code. */
PRIVATE inline real trace_normalize_direction(vector3f *vector)
{
	real distance = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
	if (!(fabs(distance) < 0.0001f))
	{
		real scale = 1.0f / distance;
		vector->i = scale * vector->i;
		vector->j = ((vector3f volatile *)vector)->j * scale;
		vector->k = vector->k * scale;
	}
	else
		distance = 0.0f;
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

bool obstacle_list_cast_ray(s_obstacle_list const *list, short ignore_index, point2f const *origin,
	point2f const *direction, real radius, real maximum_distance, bool ignore_flagged, s_obstacle_hit *hit);

// Finds the nearest blocking edge or obstacle across the width of the route. A missing start sector
// always blocks. Unless first is set, also require an upward-facing start and test the center and
// both sides for edges. A side hit counts only if the center or the way from the hit to the end is blocked.
// @retail 0x26ccb0
bool __stdcall avoidance_trace_clearance(s_pathfinding_data const *pathfinding, s_obstacle_list const *obstacles,
	short ignored_obstacle, point2f const *origin, long sector, long target_sector, point2f const *direction,
	real radius, real distance, bool first, bool stop_at_goal, bool ignore_flagged,
	s_path_location const *location, s_avoidance_trace *trace)
{
	bool hit = false;
	trace->distance = distance;
	trace->sector = NONE;
	trace->edge = 0xffff;
	trace->obstacle = NONE;
	trace->group = NONE;
	if (sector == NONE || sector == 0xffff)
		return true;
	// stop_at_goal discounts hits in the final radius, except a blocked center trace that
	// stops outside the requested target sector.
	real limit = stop_at_goal ? distance - radius : distance;
	point3f start = {origin->x, origin->y, 0.0f};
	vector3f forward = {direction->x, direction->y, 0.0f};
	s_sector_trace_result offset, side, center;
	if (!first)
	{
		if (!(pathfinding->nodes[sector].flags & 0x10))
			return true;
		point3f end;
		point3d_add_scaled_vector(&start, &forward, distance, &end);
		if (path_trace_sectors(pathfinding, &start, sector, target_sector, &forward, distance, location,
			(s_path_trace_result *)&center) &&
			(center.distance < limit || (target_sector != NONE && center.sector_index != target_sector)))
		{
			hit = true;
			trace->distance = center.distance;
			trace->edge = center.edge_index;
		}
		vector3f lateral = {0.0f - direction->y, direction->x, 0.0f};
		path_trace_sectors(pathfinding, &start, sector, NONE, &lateral, radius, NULL, (s_path_trace_result *)&offset);
		if (path_trace_sectors(pathfinding, &offset.point, offset.sector_index, NONE, &forward,
			trace->distance, location, (s_path_trace_result *)&side) &&
			side.distance < trace->distance && side.distance < limit &&
			(center.blocked || path_is_segment_blocked(pathfinding, &side.point, &end, side.sector_index, target_sector, location)))
		{
			hit = true;
			trace->distance = side.distance;
			trace->edge = side.edge_index;
		}
		lateral.i *= -1.0f;
		lateral.j *= -1.0f;
		lateral.k *= -1.0f;
		path_trace_sectors(pathfinding, &start, sector, NONE, &lateral, radius, NULL, (s_path_trace_result *)&offset);
		if (path_trace_sectors(pathfinding, &offset.point, offset.sector_index, NONE, &forward,
			trace->distance, location, (s_path_trace_result *)&side) &&
			side.distance < trace->distance && side.distance < limit &&
			(center.blocked || path_is_segment_blocked(pathfinding, &side.point, &end, side.sector_index, target_sector, location)))
		{
			hit = true;
			trace->distance = side.distance;
			trace->edge = side.edge_index;
		}
	}
	if (obstacles)
	{
		s_obstacle_hit obstacle;
		if (obstacle_list_cast_ray(obstacles, ignored_obstacle, origin, direction, radius, distance, ignore_flagged, &obstacle) &&
			obstacle.distance < trace->distance && obstacle.distance < limit)
		{
			hit = true;
			trace->distance = obstacle.distance;
			trace->edge = 0xffff;
			trace->obstacle = obstacle.index;
			trace->group = obstacle.group;
		}
	}
	path_trace_sectors(pathfinding, &start, sector, target_sector, &forward, trace->distance, location,
		(s_path_trace_result *)&center);
	trace->sector = center.sector_index;
	return hit;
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
			pathfinding = structure->pathfinding;
		s_path_trace_result trace;
		result = !path_trace_sectors(pathfinding, origin, sector_index, NONE,
			&direction, distance, NULL, &trace);
		if (result)
			*output_sector = ((s_sector_trace_result *)&trace)->sector_index;
	}
	else
	{
		result = true;
		*output_sector = sector_index;
	}
	return result;
}

struct s_collision_test_result;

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
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
    long ignore_object_index, long ignore_unit_index, s_collision_test_result *result);
long pathfinding_find_contact_sector(long structure_index, long surface_index, long object_index,
    long node_index, point3f const *point);
short path_get_object_node_index(long object_index, long a);
bool path_node_point_from_world(short output_index, point3f const *point, point3f *out);

// Casts four units down from half a unit above the point along the supplied axis. Returns the contact
// sector or NONE. The sector lookup uses the ray start. The optional third argument receives the
// hit in object node coordinates when possible, otherwise in world space, or the original point on a miss.
// @retail 0x26d100
long path_probe_ground_along_axis(vector3f const *up, point3f const *point, long *unknown, s_collision_test_result *collision)
{
    long result = NONE;
    point3f start;
    start.x = up->i * 0.5f + point->x;
    start.y = up->j * 0.5f + point->y;
    start.z = up->k * 0.5f + point->z;
    vector3f direction;
    direction.i = up->i * -4.0f;
    direction.j = up->j * -4.0f;
    direction.k = up->k * -4.0f;
    s_path_collision *hit = (s_path_collision *)collision;
    s_path_node_point *output = (s_path_node_point *)unknown;
    if (collision_trace_line(0x84000d, &start, &direction, NONE, NONE, collision))
    {
        result = pathfinding_find_contact_sector(hit->structure_index, hit->surface_index, hit->object_index,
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
                short index = path_get_object_node_index(hit->object_index, hit->node_index);
                if (index == NONE)
                {
                    output->point = hit->point;
                    output->output_index = index;
                }
                else if (path_node_point_from_world(index, &hit->point, &output->point))
                    output->output_index = index;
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
    return result;
}

struct s_downward_collision_result
{
    s_path_collision collision;
    long field58;
};

// Finds the sector straight below a point, with an optional path point for the place of the hit. The third
// parameter is not used.
// @retail 0x26d0e0
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, long unused)
{
    s_downward_collision_result collision;
    // Written this way to match the original's code.
    long const *unused_reference = &unused;
    (void)unused_reference;
    *(short *)((byte *)&collision + 0x24) = NONE;
    return path_probe_ground_along_axis(g_real_math_up3d, point, (long *)output, (s_collision_test_result *)&collision);
}
