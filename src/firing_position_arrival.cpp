// @flags /O2 /arch:SSE /Gr
/* Where a flying actor has to arrive at a firing position, and which way it should face there: for a perch
   and for a landing. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "path_point_positions.h"
#include "firing_position_ownership.h"

real vector3f_normalize_get_length(vector3f *v);
bool firing_position_get_world_facing(vector3f *vector, s_reference reference);

/* Written this way to match the original's code, which never inlines it. */
__declspec(noinline) bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *vector);

// Gives the world point of a perch and a horizontal unit vector for its facing. Returns false if the
// position is missing, its facing cannot be transformed or its horizontal component is too small.
// @retail 0x262a90
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *vector)
{
	bool result = false;
	s_path_node_position *node = (s_path_node_position *)firing_position_resolve_reference(reference);

	if (node)
	{
		path_point_get_world_position(node, point);
		if (firing_position_get_world_facing(vector, reference))
		{
			vector->k = 0.0f;
			if (vector3f_normalize_get_length(vector) > 0.0f)
				result = true;
		}
	}

	return result;
}

// Gives the world point of a landing. facing is optional and gets the world's up vector.
// @retail 0x262af0
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *facing)
{
	bool result = false;
	s_path_node_position *node = (s_path_node_position *)firing_position_resolve_reference(reference);

	if (node)
	{
		path_point_get_world_position(node, point);
		if (facing)
			*facing = *g_real_math_up3d;
		result = true;
	}

	return result;
}
