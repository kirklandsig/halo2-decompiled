// @flags /O2 /Ob1 /Gr /arch:SSE

#include "base_definitions.h"
#include "real_math_types.h"
#include "render_view_records.h"
#include "globals.h"
#include "object_bounds.h"

// Gives the center and radius of the object's bounding sphere. out gets the bits of the radius, which is a
// real.
// @retail 0x30c60
void object_center_and_radius(dword handle, point3f *position, long *out)
{
	s_obj *obj = ((s_obj_array *)g_object_headers->data)->elements[handle & 0xffff].obj;
	*position = obj->position;
	*out = obj->bounds_radius;
}
