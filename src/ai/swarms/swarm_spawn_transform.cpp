// @flags /O2 /arch:SSE /Gr
// The place and the direction of a swarm that an effect spawns.

#include "base_definitions.h"
#include "globals.h"
#include "matrix_products.h"
#include "swarm_spawn_transform.h"
#include "quaternion_and_segment_math.h"
#include "object_nodes_access.h"
#include "actor_lifecycle.h"

enum
{
	k_swarm_spawn_use_angles_flag = 4,
	k_single_creature_count = 1
};

// Turns a direction by a node's matrix and applies the scale, but not the translation. Scales first and then
// rotates, as transform4x3f_apply_point does for a point.
__forceinline void swarm_transform_spawn_direction(transform4x3f const *matrix, vector3f const *direction, vector3f *result)
{
	real x = direction->i;
	real y = direction->j;
	real z = direction->k;
	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	result->i = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x;
	result->j = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x;
	result->k = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x;
}

// Returns true when it constructs a placement for one creature at the effect's position
// facing along the effect's forward axis. The effect matrix is relative to the source
// object's node, or in world space without an object.
// An invalid node returns false without writing the placement.
// @retail 0x2907d0
bool swarm_build_spawn_placement(long source_object_index, short node_index, transform4x3f const *matrix,
	s_actor_spawn_placement *placement)
{
	bool result = true;
	point3f world_position = *g_real_math_origin3d;
	vector3f world_direction;
	if (source_object_index != NONE)
	{
		long node_count;
		transform4x3f const *node_matrix = object_nodes_get(source_object_index, &node_count);
		if (node_index < 0 || node_index >= node_count)
		{
			result = false;
		}
		else
		{
			node_matrix += node_index;
			transform4x3f_apply_point(node_matrix, &matrix->position, &world_position);
			swarm_transform_spawn_direction(node_matrix, &matrix->forward, &world_direction);
		}
	}
	else
	{
		world_position = matrix->position;
		world_direction = matrix->forward;
	}
	if (result)
	{
		// The caller supplies raw storage. Run the constructor in place only after the node check.
		placement->s_actor_spawn_placement::s_actor_spawn_placement();
		placement->position = world_position;
		placement->binding_index = NONE;  // The spawn point needs no further path node transform.
		vector3f_get_yaw_and_pitch(&placement->facing, &world_direction);
		placement->flags = k_swarm_spawn_use_angles_flag;
		placement->creature_count = k_single_creature_count;
	}
	return result;
}
