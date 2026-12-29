// @flags /O2 /arch:SSE /Gr
/* Tells whether a point lies inside the collision model of an object, in the pose and with the permutations
   that the object has at the moment. */

#include "base_definitions.h"
#include "real_math_types.h"
#include "collision_model_lookup.h"
#include "collision_object_containment.h"
#include "structure_cluster_portals.h"

enum
{
	k_bsp_root_node = 0
};

// Tells whether a world point lies inside an object's collision model. A point with no leaf in any one of the
// selected BSPs is in solid space. Each BSP belongs to a model node. The test uses the point in that node's
// coordinates, or the local origin if the node's scale is zero.
// lookup_reference is there to match the original's code.
// @retail 0x1efdc0
bool collision_model_is_point_inside(s_collision_model_lookup *lookup, const point3f *point)
{
	s_collision_model_lookup *const *lookup_reference = &lookup;
	s_collision_model_walk iterator;
	collision_model_bsp_iterator_initialize((dword)(*lookup_reference)->found_collision_tag, (s_collision_walk_start *)&iterator,
		(s_model_collision_mappings *)(*lookup_reference)->model_tag_data, (*lookup_reference)->region_permutations);
	while (iterator.advance())
	{
		const transform4x3f *matrix = (*lookup_reference)->matrices_by_node +
			(iterator.bsp_key & k_bsp_key_node_mask);
		point3f local_point;
		if (matrix->scale != 0.0f)
		{
			real x = point->x - matrix->position.x;
			real y = point->y - matrix->position.y;
			real z = point->z - matrix->position.z;
			if (matrix->scale != 1.0f)
			{
				real inverse_scale = 1.0f / matrix->scale;
				x *= inverse_scale;
				y *= inverse_scale;
				z *= inverse_scale;
			}
			local_point.x = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
			local_point.y = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
			local_point.z = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
		}
		else
		{
			local_point.x = 0.0f;
			local_point.y = 0.0f;
			local_point.z = 0.0f;
		}
		if (bsp3d_find_leaf(iterator.current_bsp, k_bsp_root_node, &local_point) == NONE)
			return true;
	}
	return false;
}
