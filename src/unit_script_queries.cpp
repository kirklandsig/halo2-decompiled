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
#include "render_light_setup.h"
#include "unit_record.h"
#include "unit_object_type.h"

// Compare the look vector with the direction from the head marker, or the first node if the
// marker is missing. The angle must be strictly below the limit in radians. Obstacles are ignored.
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

// Search the whole inventory, including weapons the unit has put away.
// @retail 0xcd5c0
bool unit_has_weapon_definition(long unit_index, long definition_index)
{
	s_object_header_datum *headers = (s_object_header_datum *)g_object_headers->data;
	s_unit_record *unit = (s_unit_record *)headers[unit_index & 0xffff].object;
	bool result = false;

	for (long slot = 0; slot < k_unit_weapon_slot_count; slot++)
	{
		long weapon_index = unit->weapon_object_indices[slot];
		if (weapon_index != NONE && headers[weapon_index & 0xffff].object->definition_index == definition_index)
		{
			result = true;
			break;
		}
	}
	return result;
}
