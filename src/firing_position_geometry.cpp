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
#include "firing_position_geometry.h"
#include "render_light_setup.h"
#include "vocalization_selection.h"

enum
{
	_cover_side_none = 0,
	_cover_side_start = 1,
	_cover_side_end = 2
};

#define k_firing_position_faces_up_flag 0x80
#define k_edge_corner_start_flag 0x10
#define k_edge_corner_end_flag 0x20
#define k_cover_corner_distance_limit 0.4f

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
bool firing_position_get_world_facing(vector3f *facing, s_reference reference)
{
	s_firing_position_orientation *orientation = (s_firing_position_orientation *)firing_position_resolve_reference(reference);
	if (orientation->flags & k_firing_position_faces_up_flag)
	{
		*facing = *g_real_math_up3d;
		return true;
	}
	vector3f local_direction;
	real pitch_cosine = (real)cos(orientation->pitch);
	local_direction.i = (real)cos(orientation->yaw) * pitch_cosine;
	local_direction.j = (real)sin(orientation->yaw) * pitch_cosine;
	local_direction.k = (real)sin(orientation->pitch);
	return path_node_vector_to_world(orientation->output_index, &local_direction, facing);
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

// Looks for a marked corner less than 0.4 units along the edge from the nearest point to the position.
// An optional world direction must not oppose the edge normal. It selects the first end only when
// directed toward that end, otherwise the second. The optional point and normal use the edge's coordinates.
// @retail 0x29d7b0
bool firing_position_find_cover_corner(long edge_index, s_pathfinding_data *pathfinding, s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side)
{
	bool result = false;
	if (edge_index >= 0 && edge_index < *(long *)((byte *)pathfinding + 8))
	{
		vector3f edge_normal;
		if (pathfinding_get_edge_normal(pathfinding, edge_index, &edge_normal))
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
				s_pathfinding_edge *edge = &pathfinding->edges[edge_index];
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
						*side = _cover_side_none;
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
					// Edge flags 0x10 and 0x20 mark the first and second ends. With no match the point
					// stays at the projection and the optional side stays zero.
					if (check_start && k_cover_corner_distance_limit > position && (((byte *)edge)[5] & k_edge_corner_start_flag))
					{
						result = true;
						position = 0.0f;
						if (side)
							*side = _cover_side_start;
					}
					if (check_end)
					{
						if (k_cover_corner_distance_limit > length - position && (((byte *)edge)[5] & k_edge_corner_end_flag))
						{
							result = true;
							position = length;
						}
						// Without a direction even a match at the first end changes side from 1 to 2.
						if (result && side)
							*side = _cover_side_end;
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
