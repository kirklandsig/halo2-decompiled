// @flags /O2 /arch:SSE /Gr
// The direction a firing position faces and the nearby corner of a pathfinding edge an actor can use
// as cover. Firing positions can move with an object, so the cover test uses the edge's coordinates.

#include "base_definitions.h"
#include "real_math_types.h"
#include "globals.h"
#include "firing_position_scoring.h"
#include "firing_position_ownership.h"
#include "pathfinding_surfaces.h"
#include "layout_checks.h"
#include <math.h>
#include "firing_position_geometry.h"
#include "vector_magnitudes.h"
#include "path_node_bindings.h"

// The end of the edge where the cover corner lies. The normal of the edge points away from the actor in cover, who has
// the first vertex on the right and the second on the left. e_cover_side in firing_position_approaches.h has the same
// values under those names.
enum
{
	_cover_side_start = 1,
	_cover_side_end = 2
};

// The corner flags are in edge->flag_bytes[1], the high byte of edge->flags.
// Both tests use a byte offset to match the original's code.
enum
{
	k_edge_corner_flags_offset = (long)offsetof(s_pathfinding_edge, flag_bytes) + 1
};

#define k_edge_corner_start_flag 0x10
#define k_edge_corner_end_flag 0x20
#define k_cover_corner_distance_limit 0.4f

// Writes the firing position's world direction and returns true if it can obtain that direction.
// The caller must supply a valid reference. Yaw and pitch are relative to the supporting object,
// if any. The faces-up flag always gives world up and succeeds.
// @retail 0x29d6c0
bool firing_position_get_world_facing(vector3f *facing, s_reference reference)
{
	s_firing_position_definition_view *orientation = firing_position_resolve_reference(reference);
	if (orientation->flags_low & k_firing_position_faces_up_flag)
	{
		*facing = *g_real_math_up3d;
		return true;
	}
	vector3f local_direction;
	real pitch_cosine = (real)cos(orientation->pitch);
	local_direction.i = (real)cos(orientation->yaw) * pitch_cosine;
	local_direction.j = (real)sin(orientation->yaw) * pitch_cosine;
	local_direction.k = (real)sin(orientation->pitch);
	return path_node_vector_to_world(orientation->binding_index, &local_direction, facing);
}

// Returns the edge by its index in this pathfinding mesh. The index must already be valid.
PRIVATE __forceinline s_pathfinding_edge const *pathfinding_get_edge(s_pathfinding_data const *pathfinding, long edge_index)
{
	return &pathfinding->edges[edge_index];
}

// Writes the edge's horizontal unit normal and returns true if the edge's horizontal length is at least
// 0.0001 units, the limit of vector3f_normalize_get_length.
// Seen from above, the normal points a quarter turn clockwise from the direction
// from the first vertex to the second. A shorter horizontal length gives false.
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

// Projects the firing position onto the edge and returns true if the point snaps to a marked corner within reach.
// The optional direction is in world space. The point and normal stay in the edge's coordinates.
// @retail 0x29d7b0
bool firing_position_find_cover_corner(long edge_index, s_pathfinding_data *pathfinding,
	s_firing_position_source_record *definition,
	vector3f const *direction, point3f *point, vector3f *normal, char *side)
{
	bool result = false;
	if (edge_index >= 0 && edge_index < pathfinding->edge_count)
	{
		vector3f edge_normal;
		if (pathfinding_get_edge_normal(pathfinding, edge_index, &edge_normal))
		{
			// Reject directions opposing the edge normal.
			vector3f local_direction;
			bool facing = true;
			if (direction)
			{
				path_node_vector_from_world(definition->binding_index, direction, &local_direction);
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
