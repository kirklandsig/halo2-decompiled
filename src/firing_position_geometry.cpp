// @flags /O2 /arch:SSE /Gr
// Firing positions can move with an object. Test cover in the coordinates of the edge.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "firing_position_scoring.h"
#include "firing_position_ownership.h"
#include "pathfinding_surfaces.h"
#include "layout_checks.h"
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
// The corner flags are in the high byte of edge->flags. Keep the byte offset; direct indexing changes the corner test's code.
enum
{
	k_edge_corner_flags_offset = (long)offsetof(s_pathfinding_edge, flags_and_surface_index) + 1
};

#define k_edge_corner_start_flag 0x10
#define k_edge_corner_end_flag 0x20
#define k_cover_corner_distance_limit 0.4f

struct s_firing_position_orientation
{
	s_firing_position_source_record definition;
	real yaw;
	real pitch;
};

CHECK_SIZE(s_firing_position_orientation, 0x20);
CHECK_OFFSET(s_firing_position_orientation, yaw, 0x18);

// The angles are relative to the supporting object. Straight up always means world up.
// @retail 0x29d6c0
bool firing_position_get_world_facing(vector3f *facing, s_reference reference)
{
	s_firing_position_orientation *orientation = (s_firing_position_orientation *)firing_position_resolve_reference(reference);
	if (orientation->definition.flags & k_firing_position_faces_up_flag)
	{
		*facing = *g_real_math_up3d;
		return true;
	}
	vector3f local_direction;
	real pitch_cosine = (real)cos(orientation->pitch);
	local_direction.i = (real)cos(orientation->yaw) * pitch_cosine;
	local_direction.j = (real)sin(orientation->yaw) * pitch_cosine;
	local_direction.k = (real)sin(orientation->pitch);
	return path_node_vector_to_world(orientation->definition.output_index, &local_direction, facing);
}

PRIVATE __forceinline s_pathfinding_edge const *pathfinding_get_edge(s_pathfinding_data const *pathfinding, long edge_index)
{
	return &pathfinding->edges[edge_index];
}

// Turn the edge clockwise a quarter turn as seen from above. A vertical edge has no horizontal normal.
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

// Snap the nearest point on the edge to a marked corner within reach.
// The optional direction is in world space. The point and normal stay in the edge's coordinates.
// @retail 0x29d7b0
bool firing_position_find_cover_corner(long edge_index, s_pathfinding_data *pathfinding,
	s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side)
{
	bool result = false;
	if (edge_index >= 0 && edge_index < *(long *)pathfinding->edge_count)
	{
		vector3f edge_normal;
		if (pathfinding_get_edge_normal(pathfinding, edge_index, &edge_normal))
		{
			// Reject directions opposing the edge normal.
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
					// Project the firing position onto the finite edge.
					vector3f offset;
					vector3d_from_points3d(first, &definition->position, &offset);
					real distance_along_edge = dot3f(&offset, &delta);
					if (0.0f > distance_along_edge)
						distance_along_edge = 0.0f;
					else if (distance_along_edge > length)
						distance_along_edge = length;
					if (side)
						*side = _cover_side_none;

					// The horizontal tangent points back toward the first vertex.
					vector3f toward_start;
					toward_start.i = edge_normal.j;
					toward_start.j = 0.0f - edge_normal.i;
					toward_start.k = edge_normal.k;
					bool check_start;
					bool check_end;
					if (direction)
					{
						if (dot3f(&toward_start, &local_direction) > 0.0f)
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

					// With no direction, try both corners in order.
					if (check_start && k_cover_corner_distance_limit > distance_along_edge &&
						(((byte *)edge)[k_edge_corner_flags_offset] & k_edge_corner_start_flag))
					{
						result = true;
						distance_along_edge = 0.0f;
						if (side)
							*side = _cover_side_start;
					}
					if (check_end)
					{
						if (k_cover_corner_distance_limit > length - distance_along_edge &&
							(((byte *)edge)[k_edge_corner_flags_offset] & k_edge_corner_end_flag))
						{
							result = true;
							distance_along_edge = length;
						}
						// With no direction, a start match alone also reports the end side.
						// The point stays at the start unless the end matched too.
						if (result && side)
							*side = _cover_side_end;
					}

					// Even if neither corner qualifies, return the projection through point.
					point3f projected;
					projected.x = delta.i * distance_along_edge + first->x;
					projected.y = delta.j * distance_along_edge + first->y;
					projected.z = delta.k * distance_along_edge + first->z;
					if (point)
						*point = projected;
				}
			}
		}
	}
	return result;
}
