// @flags /O2 /arch:SSE /Gr
/* Two questions about units, asked by scripts and by the game's own rules: whether a unit looks toward a
   point, and whether it carries a weapon of a given kind. */

#include "string_handles.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_markers.h"
#include <math.h>
#include "unit_script_queries.h"
#include "vector_magnitudes.h"
#include "unit_record.h"
#include "unit_object_type.h"

// Tells whether the unit looks toward a point at an angle strictly below the limit in radians.
// Measures from the head marker or, if it is missing, the first node. Obstacles are ignored.
// @retail 0xcc2b0
bool unit_is_facing_point(long unit_index, point3f const *point, real angle)
{
	bool result = false;

	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_RECORD_AT(unit_index);
		s_object_marker marker;
		point3f head;
		vector3f to_point;

		object_find_markers(unit_index, _marker_head, &marker, 1, false);
		head = marker.matrix.position;
		to_point.i = point->x - head.x;
		to_point.j = point->y - head.y;
		to_point.k = point->z - head.z;
		vector3f_normalize_get_length(&to_point);
		if (to_point.k * unit->look_vector.k + to_point.j * unit->look_vector.j
			+ to_point.i * unit->look_vector.i > cos(angle))
			result = true;
	}
	return result;
}

// Tells whether the unit carries a weapon of the given definition, in hand or put away.
// @retail 0xcd5c0
bool unit_has_weapon_definition(long unit_index, long definition_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	/* The same header array supplies the unit and its weapons. */
	s_unit_record *unit = ((s_unit_header *)headers)[unit_index & k_object_pool_index_mask].unit;
	bool result = false;

	for (long slot = 0; slot < k_unit_weapon_slot_count; slot++)
	{
		long weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE && headers[weapon_index & k_object_pool_index_mask].object->definition_index == definition_index)
		{
			result = true;
			break;
		}
	}
	return result;
}
