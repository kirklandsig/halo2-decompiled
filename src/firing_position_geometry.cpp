// @flags /O2 /arch:SSE /Gr
/* The way a firing position faces, and the corner of a pathfinding edge near it that an actor can use as
   cover. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "path_point_positions.h"
#include "firing_position_ownership.h"
#include "pathfinding_surfaces.h"
#include <math.h>

real vector3f_normalize_get_length(vector3f *vector);

struct s_firing_position_orientation
{
	byte field_0[0xc];
	short output_index;
	byte flags;
	byte field_f[9];
	real yaw;
	real pitch;
};

// Turns the stored yaw and pitch into a world direction. A position with flag 0x80 faces straight up. The
// angles are relative to the object that the position is on, if any.
// @retail 0x29d6c0
bool firing_position_get_world_facing(vector3f *vector, s_reference reference)
{
	s_firing_position_orientation *orientation = (s_firing_position_orientation *)firing_position_resolve_reference(reference);
	if (orientation->flags & 0x80)
	{
		*vector = *g_real_math_up3d;
		return true;
	}
	vector3f local_direction;
	real pitch_cosine = (real)cos(orientation->pitch);
	local_direction.i = (real)cos(orientation->yaw) * pitch_cosine;
	local_direction.j = (real)sin(orientation->yaw) * pitch_cosine;
	local_direction.k = (real)sin(orientation->pitch);
	return path_node_vector_to_world(orientation->output_index, &local_direction, vector);
}

PRIVATE __forceinline s_pathfinding_edge const *pathfinding_get_edge(s_pathfinding_data const *pathfinding, long edge_index)
{
	return &pathfinding->edges[edge_index];
}

// Gives the level normal of an edge, of length 1: its direction from the first vertex to the second, turned a
// quarter turn clockwise as seen from above. False when the edge has no length on the ground plane.
// @retail 0x29d740
bool pathfinding_get_edge_normal(s_pathfinding_data const *pathfinding, long edge_index, vector3f *normal)
{
	bool result = false;
	s_pathfinding_edge const *edge = pathfinding_get_edge(pathfinding, edge_index);
	point3f const *end = &pathfinding->vertices[edge->vertices[1]];
	point3f const *start = &pathfinding->vertices[edge->vertices[0]];
	real delta_x = end->x - start->x;
	real delta_y = end->y - start->y;
	normal->i = delta_y;
	normal->j = 0.0f - delta_x;
	normal->k = 0.0f;
	if (vector3f_normalize_get_length(normal) > 0.0f)
		result = true;
	return result;
}

#include "firing_position_scoring.h"

// Looks for a corner to take cover at: an end of the edge that is marked as usable (bit 0x10 of the flags for
// the first vertex, 0x20 for the second) and within 0.4 units of the point on the edge nearest to the
// position. direction is in world space and optional. With it, the edge must not face against it, and only
// the end that it leans toward counts. point, normal and side are optional too. point gets the corner, or
// the nearest point when there is none. side gets 0 for no corner, 1 for the first vertex and 2 for the
// second. Without direction it is 2 for a corner at the first vertex as well, as in the original.
// @retail 0x29d7b0
bool firing_position_find_cover_corner(long index, s_pathfinding_data *pathfinding, s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side)
{
	bool result = false;
	if (index >= 0 && index < *(long *)((byte *)pathfinding + 8))
	{
		vector3f edge_normal;
		if (pathfinding_get_edge_normal(pathfinding, index, &edge_normal))
		{
			vector3f local_direction;
			bool facing = true;
			if (direction)
			{
				path_node_vector_from_world(definition->output_index, direction, &local_direction);
				if (0.0f > dot3f(&edge_normal, &local_direction))
					facing = false;
			}
			if (facing)
			{
				if (normal)
					*normal = edge_normal;
				s_pathfinding_edge *edge = &pathfinding->edges[index];
				point3f *first = &pathfinding->vertices[edge->vertices[0]];
				vector3f delta;
				vector3d_from_points3d(first, &pathfinding->vertices[edge->vertices[1]], &delta);
				real length = vector3f_normalize_get_length(&delta);
				if (length > 0.0f)
				{
					vector3f offset;
					vector3d_from_points3d(first, (point3f const *)definition, &offset);
					real position = dot3f(&offset, &delta);
					if (0.0f > position)
						position = 0.0f;
					else if (position > length)
						position = length;
					if (side)
						*side = 0;
					vector3f edge_direction;
					edge_direction.i = edge_normal.j;
					edge_direction.j = 0.0f - edge_normal.i;
					edge_direction.k = edge_normal.k;
					bool check_start;
					bool check_end;
					if (direction)
					{
						if (dot3f(&edge_direction, &local_direction) > 0.0f)
						{
							check_start = true;
							check_end = false;
						}
						else
						{
							check_start = false;
							check_end = true;
						}
					}
					else
					{
						check_start = true;
						check_end = true;
					}
					if (check_start && 0.4f > position && (((byte *)edge)[5] & 0x10))
					{
						result = true;
						position = 0.0f;
						if (side)
							*side = 1;
					}
					if (check_end)
					{
						if (0.4f > length - position && (((byte *)edge)[5] & 0x20))
						{
							result = true;
							position = length;
						}
						if (result && side)
							*side = 2;
					}
					point3f projected;
					projected.x = delta.i * position + first->x;
					projected.y = delta.j * position + first->y;
					projected.z = delta.k * position + first->z;
					if (point)
						*point = projected;
				}
			}
		}
	}
	return result;
}
