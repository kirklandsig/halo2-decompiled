// @flags /O2 /arch:SSE /Gr
// The place and the direction of a swarm that an effect spawns.

#include "base_definitions.h"
#include "globals.h"
#include "matrix_products.h"
#include "object_queries.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include <math.h>
#include <new>
#include "swarm_spawn_transform.h"
#include "quaternion_and_segment_math.h"
#include "object_nodes_access.h"

#include "actor_lifecycle.h"

enum
{
	k_swarm_spawn_use_facing_flag = 4
};

// Turns a direction by the rotation of a matrix, and scales it too.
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

// Fills the placement of a single creature that faces the forward direction of matrix. matrix
// is relative to a node of the object, or to the world if there is no object. Returns false, with the
// placement untouched, if the object has no such node.
// @retail 0x2907d0
bool swarm_build_spawn_placement(long source_object_index, short node_index, transform4x3f const *matrix, s_actor_spawn_placement *placement)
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
		placement->s_actor_spawn_placement::s_actor_spawn_placement();
		placement->position = world_position;
		placement->output_index = NONE;
		vector3f_get_yaw_and_pitch(&placement->facing_angles, &world_direction);
		placement->spawn_flags = k_swarm_spawn_use_facing_flag;
		placement->creature_count = 1;
	}
	return result;
}
