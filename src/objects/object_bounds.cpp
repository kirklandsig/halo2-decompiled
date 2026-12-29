// @flags /O2 /Ob1 /Gr /arch:SSE
// Reads an object's bounding sphere center and radius.

#include "base_definitions.h"
#include "real_math_types.h"
#include "object_datum.h"
#include "globals.h"
#include "object_bounds.h"

// Gives the center and radius of an object's bounding sphere to the HUD waypoint and shadow routines.
// The caller receives the raw bits of the floating-point radius.
// @retail 0x30c60
void object_center_and_radius(dword object_index, point3f *center, long *radius_bits)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	*center = object->bounds_center;
	*radius_bits = *(long *)&object->bounds_radius;
}
