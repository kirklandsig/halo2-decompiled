// @flags /O2 /arch:SSE /Gr
/* Finds where a flying actor arrives at a firing position, a place from which actors fight. The actor
   perches there or lands. Perching needs a horizontal facing. Landing uses world up to align the
   animation and keeps the actor's heading. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "path_point_positions.h"
#include "firing_position_ownership.h"
#include "vector_magnitudes.h"
#include "firing_position_geometry.h"
#include "path_node_bindings.h"

/* Finds the perch point and its horizontal facing. Written this way to match the original's code,
   which never inlines it. */
__declspec(noinline) bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *facing);

// Gives the world point of a perch and a horizontal unit vector for its facing. Returns false if the
// position is missing, its facing cannot be transformed or its horizontal component is too small.
// @retail 0x262a90
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *facing)
{
	bool result = false;
	s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);

	if (definition)
	{
		path_point_get_world_position(&definition->point, point);
		if (firing_position_get_world_facing(facing, reference))
		{
			facing->k = 0.0f;
			if (vector3f_normalize_get_length(facing) > 0.0f)
				result = true;
		}
	}

	return result;
}

// Gives the landing point in world coordinates and, if requested, world up for alignment.
// The position can follow a node of an object. If that node is unavailable, gives the stored coordinates
// without converting them. Returns false only if the firing position is missing.
// @retail 0x262af0
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *alignment_direction)
{
	bool result = false;
	s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);

	if (definition)
	{
		path_point_get_world_position(&definition->point, point);
		if (alignment_direction)
			*alignment_direction = *g_real_math_up3d;
		result = true;
	}

	return result;
}
