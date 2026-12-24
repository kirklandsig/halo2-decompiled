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

// The place where an actor is created and its settings. The constructor is in squad_management.cpp.
// output_index is NONE for a position in the world; yaw holds the yaw and the pitch.
struct s_actor_position_state
{
	s_actor_position_state();
	long flags;
	point3f position;
	short output_index;
	byte unknown12[2];
	vector2f yaw;
	long spawn_flags;
	short field20;
	short field22;
	short field24;
	byte unknown26[2];
	short field28;
	short field2a;
	short field2c;
	short creature_count;
	long field30;
	long field34;
	real field38;
	short field3c;
	short field3e;
	byte field40;
	byte unknown41[0x60 - 0x41];
	short field60;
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

vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);
transform4x3f *object_nodes_get(long object_index, long *node_count);

// Fills the placement of a single creature that faces the forward direction of matrix (spawn_flags 4). matrix
// is relative to a node of the object, or to the world if there is no object. Returns false, with the
// placement untouched, if the object has no such node.
// @retail 0x2907d0
bool swarm_build_spawn_placement(long source_object_index, short node_index, transform4x3f const *matrix, s_actor_position_state *placement)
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
		placement->s_actor_position_state::s_actor_position_state();
		placement->position = world_position;
		placement->output_index = NONE;
		vector3f_get_yaw_and_pitch(&placement->yaw, &world_direction);
		placement->spawn_flags = 4;
		placement->creature_count = 1;
	}
	return result;
}
