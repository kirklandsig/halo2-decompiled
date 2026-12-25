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

/* the direction the unit looks in */
struct s_unit_facing_view
{
	byte unknown000[0x18c];
	vector3f facing;
};

struct s_unit_facing_header_view
{
	byte unknown00[8];
	s_unit_facing_view *object;
};

// Tells whether a point lies less than an angle (in radians) away from the direction the unit looks in, seen
// from its head (marker 0x4000095). Whether something is in the way is not tested.
// @retail 0xcc2b0
bool unit_is_facing_point(long unit_index, point3f const *point, real angle)
{
	bool result = false;

	if (unit_index != NONE)
	{
		s_unit_facing_view *unit = ((s_unit_facing_header_view *)g_object_headers->data)[unit_index & 0xffff].object;
		s_object_marker marker;
		point3f head;
		vector3f vector;

		object_find_markers(unit_index, _marker_head, &marker, 1, false);
		head = marker.matrix.position;
		vector.i = point->x - head.x;
		vector.j = point->y - head.y;
		vector.k = point->z - head.z;
		vector3f_normalize_get_length(&vector);
		if (vector.k * unit->facing.k + vector.j * unit->facing.j + vector.i * unit->facing.i > cos(angle))
			result = true;
	}
	return result;
}

/* the unit's four weapon slots */
struct s_unit_weapon_slots_view
{
	byte unknown000[0x218];
	long weapon_object_indices[4];
};

struct s_carried_weapon_definition_view
{
	long definition_index;
};

struct s_unit_inventory_object_header
{
	byte unknown00[8];
	void *object;
};

/* whether a unit carries a weapon of the given definition in any of its slots, in hand or not */
// @retail 0xcd5c0
bool unit_has_weapon_definition(long unit_index, long definition_index)
{
	s_unit_inventory_object_header *headers = (s_unit_inventory_object_header *)g_object_headers->data;
	s_unit_weapon_slots_view *unit = (s_unit_weapon_slots_view *)headers[unit_index & 0xffff].object;
	bool result = false;

	for (long i = 0; i < 4; i++)
	{
		long weapon_index = unit->weapon_object_indices[i];
		if (weapon_index != NONE && ((s_carried_weapon_definition_view *)headers[weapon_index & 0xffff].object)->definition_index == definition_index)
		{
			result = true;
			break;
		}
	}
	return result;
}
